/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Message that handles the flattened form of a message:
// details::MessageFlattener, which writes and reads it, and flatten(),
// unflatten() and from_flattened(). The other parts are in message.cpp and the
// other message_*.cpp files.

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/looper_port.hpp>  // IWYU pragma: keep, destroys a Message
#include <libngui/private/message_fields.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace ngui {

namespace details {

// Writes and reads the flattened form. The format (version 1, all numbers
// little-endian):
//   "NGMS" u8 version  u32 what  u32 field_count
//   per field: u32 nameLength, name, u32 type, u32 item_count (>= 1), items
//   items: bool u8 (0 or 1); integers in their width; float, double and the
//   floats of Point (2), Rect (4), Size (2), Color (4) as IEEE bits;
//   String, Message (flattened) and raw data as u32 length and bytes;
//   Alignment as two i8 (HorizontalAlignment, VerticalAlignment).
class MessageFlattener {
 public:
  static constexpr std::uint8_t version = 1;
  static constexpr int max_depth = 64;

  // A count or a length as the format holds it, in 32 bits; nothing if it
  // does not fit there.
  static constexpr std::optional<std::uint32_t> counted(std::uint64_t count) {
    if (count > std::numeric_limits<std::uint32_t>::max()) {
      return std::nullopt;
    }
    return static_cast<std::uint32_t>(count);
  }

  static std::expected<void, Error> write(const Message& message,
                                          std::vector<std::byte>& out) {
    const std::size_t start = out.size();
    for (const char c : {'N', 'G', 'M', 'S'}) {
      out.push_back(static_cast<std::byte>(c));
    }
    out.push_back(static_cast<std::byte>(version));
    put(out, message.what);
    if (const auto fields = put_count(out, message.fields_.size()); !fields) {
      out.resize(start);
      return fields;
    }
    for (const Message::Field& field : message.fields_) {
      const std::expected<void, Error> written = write_field(field, out);
      if (!written.has_value()) {
        out.resize(start);
        return std::unexpected(Error{
            .code = written.error().code,
            .message =
                "field \"" + field.name + "\": " + written.error().message});
      }
    }
    return {};
  }

  static std::expected<Message, Error> read(std::span<const std::byte> data,
                                            int depth) {
    if (depth > max_depth) {
      return failure(ErrorCode::out_of_range, "messages nested too deeply");
    }
    Reader reader{data};
    std::array<std::byte, 5> magic{};
    if (!reader.take(magic) || magic[0] != std::byte{'N'} ||
        magic[1] != std::byte{'G'} || magic[2] != std::byte{'M'} ||
        magic[3] != std::byte{'S'}) {
      return failure(ErrorCode::bad_data, "not a flattened message");
    }
    if (magic[4] != std::byte{version}) {
      return failure(ErrorCode::bad_data,
                     "unknown version of the flattened form");
    }

    Message message;
    std::uint32_t field_count = 0;
    if (!reader.get(message.what) || !reader.get(field_count)) {
      return truncated();
    }
    // Every field takes at least 13 bytes; a count beyond that is a lie.
    if (field_count > reader.left() / 13) {
      return truncated();
    }
    message.fields_.reserve(reservation(field_count));
    // The names read so far, for the check for a repeated one: views of
    // the data, which outlives the reading (the fields' own strings move
    // as fields_ grows).
    std::unordered_set<std::string_view> names;
    names.reserve(reservation(field_count));
    for (std::uint32_t f = 0; f < field_count; f++) {
      std::expected<Message::Field, Error> field =
          read_field(reader, names, depth);
      if (!field.has_value()) {
        return std::unexpected(field.error());
      }
      message.fields_.push_back(std::move(*field));
    }
    if (reader.left() != 0) {
      return failure(ErrorCode::bad_data, "bytes after the message");
    }
    return message;
  }

  // A message just read is a new scripting message: its last specifier is the
  // current one.
  static void start_at_last_specifier(Message& message) {
    const Message::Field* specifiers = message.find_field(specifier_field);
    if (specifiers != nullptr && specifiers->type == TypeCode::message) {
      message.current_specifier_ =
          static_cast<std::int32_t>(specifiers->items.size()) - 1;
    }
  }

 private:
  struct Reader {
    std::span<const std::byte> data;

    [[nodiscard]] std::size_t left() const { return data.size(); }

    template <std::size_t N>
    bool take(std::array<std::byte, N>& bytes) {
      if (data.size() < N) {
        return false;
      }
      std::copy_n(data.begin(), N, bytes.begin());
      data = data.subspan(N);
      return true;
    }

    template <typename T>
    bool get(T& value) {
      std::array<std::byte, sizeof(T)> bytes{};
      if (!take(bytes)) {
        return false;
      }
      using Bits = std::conditional_t<
          sizeof(T) == 1, std::uint8_t,
          std::conditional_t<sizeof(T) == 2, std::uint16_t,
                             std::conditional_t<sizeof(T) == 4, std::uint32_t,
                                                std::uint64_t>>>;
      Bits bits = 0;
      for (std::size_t i = 0; i < sizeof(T); i++) {
        bits = static_cast<Bits>(
            bits |
            static_cast<Bits>(static_cast<Bits>(bytes.at(i)) << (8 * i)));
      }
      value = std::bit_cast<T>(bits);
      return true;
    }

    bool get_bytes(std::span<const std::byte>& bytes) {
      std::uint32_t length = 0;
      if (!get(length) || length > data.size()) {
        return false;
      }
      bytes = data.first(length);
      data = data.subspan(length);
      return true;
    }
  };

  static std::unexpected<Error> truncated() {
    return failure(ErrorCode::bad_data, "the flattened message is truncated");
  }

  // Reads a field; \a names holds the names read so far, for the check for
  // a repeated one.
  static std::expected<Message::Field, Error> read_field(
      Reader& reader, std::unordered_set<std::string_view>& names, int depth) {
    std::span<const std::byte> name;
    std::uint32_t type = 0;
    std::uint32_t item_count = 0;
    if (!reader.get_bytes(name) || !reader.get(type) ||
        !reader.get(item_count)) {
      return truncated();
    }
    Message::Field field;
    field.name.assign(ngui::details::byte_pointer<char>(name.data()),
                      name.size());
    field.type = static_cast<TypeCode>(type);
    if (field.name.empty() ||
        !names
             .emplace(ngui::details::byte_pointer<char>(name.data()),
                      name.size())
             .second) {
      return failure(ErrorCode::bad_data, "empty or repeated field name");
    }
    if (item_count == 0 || item_count > reader.left()) {
      return truncated();
    }
    if (field.type == TypeCode::any || field.type == TypeCode::pointer ||
        field.type == TypeCode::messenger) {
      return failure(ErrorCode::bad_data,
                     "a field of type " + details::code_text(field.type));
    }
    if (item_count > reader.left() / minimum_item_size(field.type)) {
      return truncated();
    }
    field.items.reserve(reservation(item_count));
    for (std::uint32_t i = 0; i < item_count; i++) {
      std::expected<Message::Item, Error> item =
          read_item(field.type, reader, depth);
      if (!item.has_value()) {
        return std::unexpected(item.error());
      }
      field.items.push_back(std::move(*item));
    }
    return field;
  }

  // The fewest bytes an item of \a type takes in the flattened form.
  static std::size_t minimum_item_size(TypeCode type) {
    switch (type) {
      case TypeCode::boolean:
      case TypeCode::int8:
      case TypeCode::uint8:
        return 1;
      case TypeCode::int16:
      case TypeCode::uint16:
      case TypeCode::alignment:
        return 2;
      case TypeCode::int32:
      case TypeCode::uint32:
      case TypeCode::float32:
        return 4;
      case TypeCode::int64:
      case TypeCode::uint64:
      case TypeCode::float64:
        return 8;
      case TypeCode::point:
        return 2 * sizeof(gfx::Point::x);
      case TypeCode::size:
        return 2 * sizeof(gfx::Size::w);
      case TypeCode::rect:
        return 4 * sizeof(gfx::Rect::x0);
      case TypeCode::color:
        return 4 * sizeof(gfx::Color::r);
      default:
        // a length, then the bytes
        return sizeof(std::uint32_t);
    }
  }

  // How many entries to reserve for \a count read from the data: the
  // count is checked against the bytes left, but an item in memory is
  // larger than its flattened form, and nested messages reserve again on
  // every level; beyond this, the vector grows with what is really read.
  static std::size_t reservation(std::uint32_t count) {
    return std::min<std::size_t>(count, 1024);
  }

  template <typename T>
  static void put(std::vector<std::byte>& out, T value) {
    using Bits = std::conditional_t<
        sizeof(T) == 1, std::uint8_t,
        std::conditional_t<
            sizeof(T) == 2, std::uint16_t,
            std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>>>;
    const auto bits = std::bit_cast<Bits>(value);
    for (std::size_t i = 0; i < sizeof(T); i++) {
      out.push_back(static_cast<std::byte>((bits >> (8 * i)) & 0xff));
    }
  }

  // \a count as the format's 32 bits; out_of_range, with nothing written, if
  // it does not fit there.
  static std::expected<void, Error> put_count(std::vector<std::byte>& out,
                                              std::size_t count) {
    const std::optional<std::uint32_t> fitting = counted(count);
    if (!fitting.has_value()) {
      return failure(ErrorCode::out_of_range,
                     "a count or a length beyond the 32 bits of the "
                     "flattened form");
    }
    put(out, *fitting);
    return {};
  }

  static std::expected<void, Error> put_bytes(
      std::vector<std::byte>& out, std::span<const std::byte> bytes) {
    if (const auto length = put_count(out, bytes.size()); !length) {
      return length;
    }
    out.insert(out.end(), bytes.begin(), bytes.end());
    return {};
  }

  static std::expected<void, Error> write_field(const Message::Field& field,
                                                std::vector<std::byte>& out) {
    if (const auto name = put_bytes(out, std::as_bytes(std::span(field.name)));
        !name) {
      return name;
    }
    put(out, static_cast<std::uint32_t>(field.type));
    if (const auto items = put_count(out, field.items.size()); !items) {
      return items;
    }
    for (const Message::Item& item : field.items) {
      if (const auto written = write_item(item, out); !written) {
        return written;
      }
    }
    return {};
  }

  static std::expected<void, Error> write_item(const Message::Item& item,
                                               std::vector<std::byte>& out) {
    return std::visit(
        [&](const auto& value) -> std::expected<void, Error> {
          using T = std::decay_t<decltype(value)>;
          if constexpr (std::is_same_v<T, bool>) {
            put(out, static_cast<std::uint8_t>(value ? 1 : 0));
          } else if constexpr (std::is_arithmetic_v<T>) {
            put(out, value);
          } else if constexpr (std::is_same_v<T, std::string>) {
            return put_bytes(out, std::as_bytes(std::span(value)));
          } else if constexpr (std::is_same_v<T, gfx::Point>) {
            put(out, value.x);
            put(out, value.y);
          } else if constexpr (std::is_same_v<T, gfx::Rect>) {
            put(out, value.x0);
            put(out, value.y0);
            put(out, value.x1);
            put(out, value.y1);
          } else if constexpr (std::is_same_v<T, gfx::Size>) {
            put(out, value.w);
            put(out, value.h);
          } else if constexpr (std::is_same_v<T, gfx::Color>) {
            put(out, value.r);
            put(out, value.g);
            put(out, value.b);
            put(out, value.a);
          } else if constexpr (std::is_same_v<T, const void*>) {
            return failure(ErrorCode::not_supported,
                           "pointers cannot be flattened");
          } else if constexpr (std::is_same_v<T, Messenger>) {
            return failure(ErrorCode::not_supported,
                           "messengers cannot be flattened");
          } else if constexpr (std::is_same_v<T, layout::Alignment>) {
            put(out, static_cast<std::int8_t>(value.horizontal));
            put(out, static_cast<std::int8_t>(value.vertical));
          } else if constexpr (std::is_same_v<T,
                                              std::shared_ptr<const Message>>) {
            std::vector<std::byte> nested;
            const std::expected<void, Error> written = write(*value, nested);
            if (!written.has_value()) {
              return written;
            }
            return put_bytes(out, nested);
          } else {
            return put_bytes(out, value);
          }
          return {};
        },
        item);
  }

  template <typename T>
  static std::expected<Message::Item, Error> read_value(Reader& reader) {
    T value{};
    if (!reader.get(value)) {
      return truncated();
    }
    return Message::Item(value);
  }

  static std::expected<Message::Item, Error> read_item(TypeCode type,
                                                       Reader& reader,
                                                       int depth) {
    switch (type) {
      case TypeCode::boolean: {
        std::uint8_t value = 0;
        if (!reader.get(value)) {
          return truncated();
        }
        if (value > 1) {
          return failure(ErrorCode::bad_data, "a bool other than 0 or 1");
        }
        return Message::Item(value == 1);
      }
      case TypeCode::int8:
        return read_value<std::int8_t>(reader);
      case TypeCode::uint8:
        return read_value<std::uint8_t>(reader);
      case TypeCode::int16:
        return read_value<std::int16_t>(reader);
      case TypeCode::uint16:
        return read_value<std::uint16_t>(reader);
      case TypeCode::int32:
        return read_value<std::int32_t>(reader);
      case TypeCode::uint32:
        return read_value<std::uint32_t>(reader);
      case TypeCode::int64:
        return read_value<std::int64_t>(reader);
      case TypeCode::uint64:
        return read_value<std::uint64_t>(reader);
      case TypeCode::float32:
        return read_value<float>(reader);
      case TypeCode::float64:
        return read_value<double>(reader);
      case TypeCode::point: {
        gfx::Point point{};
        if (!reader.get(point.x) || !reader.get(point.y)) {
          return truncated();
        }
        return Message::Item(point);
      }
      case TypeCode::rect: {
        gfx::Rect rect{};
        if (!reader.get(rect.x0) || !reader.get(rect.y0) ||
            !reader.get(rect.x1) || !reader.get(rect.y1)) {
          return truncated();
        }
        return Message::Item(rect);
      }
      case TypeCode::size: {
        gfx::Size size{};
        if (!reader.get(size.w) || !reader.get(size.h)) {
          return truncated();
        }
        return Message::Item(size);
      }
      case TypeCode::color: {
        gfx::Color color{};
        if (!reader.get(color.r) || !reader.get(color.g) ||
            !reader.get(color.b) || !reader.get(color.a)) {
          return truncated();
        }
        return Message::Item(color);
      }
      case TypeCode::alignment:
        return read_alignment(reader);
      default:
        break;
    }
    return read_bytes_item(type, reader, depth);
  }

  // Reads an alignment item, two i8 in range.
  static std::expected<Message::Item, Error> read_alignment(Reader& reader) {
    std::int8_t horizontal = 0;
    std::int8_t vertical = 0;
    if (!reader.get(horizontal) || !reader.get(vertical)) {
      return truncated();
    }
    if (horizontal < 0 ||
        horizontal > static_cast<std::int8_t>(
                         layout::HorizontalAlignment::use_full_width) ||
        vertical < 0 ||
        vertical > static_cast<std::int8_t>(
                       layout::VerticalAlignment::use_full_height)) {
      return failure(ErrorCode::bad_data, "an alignment out of range");
    }
    return Message::Item(layout::Alignment{
        .horizontal = static_cast<layout::HorizontalAlignment>(horizontal),
        .vertical = static_cast<layout::VerticalAlignment>(vertical)});
  }

  // Reads an item stored as a length and bytes: a string, a nested message
  // or raw data.
  static std::expected<Message::Item, Error> read_bytes_item(TypeCode type,
                                                             Reader& reader,
                                                             int depth) {
    std::span<const std::byte> bytes;
    if (!reader.get_bytes(bytes)) {
      return truncated();
    }
    if (type == TypeCode::string) {
      return Message::Item(std::string(
          ngui::details::byte_pointer<char>(bytes.data()), bytes.size()));
    }
    if (type == TypeCode::message) {
      std::expected<Message, Error> nested = read(bytes, depth + 1);
      if (!nested.has_value()) {
        return std::unexpected(nested.error());
      }
      start_at_last_specifier(*nested);
      return Message::Item(std::make_shared<const Message>(std::move(*nested)));
    }
    return Message::Item(std::vector<std::byte>(bytes.begin(), bytes.end()));
  }
};

}  // namespace details

// The limit of the format, checked here: a message that reaches it at run
// time holds 4 GiB.
static_assert(details::MessageFlattener::counted(0) == 0U);

static_assert(details::MessageFlattener::counted(0xffff'ffffULL) ==
              0xffff'ffffU);

static_assert(
    !details::MessageFlattener::counted(0x1'0000'0000ULL).has_value());

static_assert(!details::MessageFlattener::counted(~0ULL).has_value());

std::expected<std::vector<std::byte>, Error> Message::flatten() const {
  std::vector<std::byte> bytes;
  const std::expected<void, Error> written =
      details::MessageFlattener::write(*this, bytes);
  if (!written.has_value()) {
    return std::unexpected(written.error());
  }
  return bytes;
}

std::expected<void, Error> Message::unflatten(std::span<const std::byte> data) {
  std::expected<Message, Error> message = from_flattened(data);
  if (!message.has_value()) {
    return std::unexpected(message.error());
  }
  *this = std::move(*message);
  return {};
}

std::expected<Message, Error> Message::from_flattened(
    std::span<const std::byte> data) {
  std::expected<Message, Error> message =
      details::MessageFlattener::read(data, 0);
  if (message.has_value()) {
    details::MessageFlattener::start_at_last_specifier(*message);
  }
  return message;
}

}  // namespace ngui
