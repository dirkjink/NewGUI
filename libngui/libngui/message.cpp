/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/message.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/looper_port.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <format>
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

namespace {

// The fields of scripting (Haiku: B_SPECIFIER_ENTRY, B_PROPERTY_ENTRY,
// B_PROPERTY_NAME_ENTRY).
constexpr std::string_view specifier_field = "specifiers";
constexpr std::string_view property_field = "property";
constexpr std::string_view name_field = "name";

// The type of the items a typed method stores.
template <typename T>
constexpr TypeCode type_of() {
  if constexpr (std::is_same_v<T, bool>) {
    return TypeCode::boolean;
  } else if constexpr (std::is_same_v<T, std::int8_t>) {
    return TypeCode::int8;
  } else if constexpr (std::is_same_v<T, std::uint8_t>) {
    return TypeCode::uint8;
  } else if constexpr (std::is_same_v<T, std::int16_t>) {
    return TypeCode::int16;
  } else if constexpr (std::is_same_v<T, std::uint16_t>) {
    return TypeCode::uint16;
  } else if constexpr (std::is_same_v<T, std::int32_t>) {
    return TypeCode::int32;
  } else if constexpr (std::is_same_v<T, std::uint32_t>) {
    return TypeCode::uint32;
  } else if constexpr (std::is_same_v<T, std::int64_t>) {
    return TypeCode::int64;
  } else if constexpr (std::is_same_v<T, std::uint64_t>) {
    return TypeCode::uint64;
  } else if constexpr (std::is_same_v<T, float>) {
    return TypeCode::float32;
  } else if constexpr (std::is_same_v<T, double>) {
    return TypeCode::float64;
  } else if constexpr (std::is_same_v<T, std::string>) {
    return TypeCode::string;
  } else if constexpr (std::is_same_v<T, gfx::Point>) {
    return TypeCode::point;
  } else if constexpr (std::is_same_v<T, gfx::Rect>) {
    return TypeCode::rect;
  } else if constexpr (std::is_same_v<T, gfx::Size>) {
    return TypeCode::size;
  } else if constexpr (std::is_same_v<T, gfx::Color>) {
    return TypeCode::color;
  } else if constexpr (std::is_same_v<T, const void*>) {
    return TypeCode::pointer;
  } else if constexpr (std::is_same_v<T, layout::Alignment>) {
    return TypeCode::alignment;
  } else if constexpr (std::is_same_v<T, Messenger>) {
    return TypeCode::messenger;
  } else {
    return TypeCode::message;
  }
}

constexpr std::array typed_codes = {
    TypeCode::boolean,   TypeCode::int8,     TypeCode::uint8,
    TypeCode::int16,     TypeCode::uint16,   TypeCode::int32,
    TypeCode::uint32,    TypeCode::int64,    TypeCode::uint64,
    TypeCode::float32,   TypeCode::float64,  TypeCode::string,
    TypeCode::point,     TypeCode::rect,     TypeCode::size,
    TypeCode::color,     TypeCode::pointer,  TypeCode::message,
    TypeCode::alignment, TypeCode::messenger};

bool is_typed(TypeCode type) {
  return std::ranges::find(typed_codes, type) != typed_codes.end();
}

bool matches(TypeCode asked, TypeCode actual) {
  return asked == TypeCode::any || asked == actual;
}

Error missing_field(std::string_view name) {
  return Error{.code = ErrorCode::not_found,
               .message = "no field \"" + std::string(name) + "\""};
}

Error wrong_type(std::string_view name) {
  return Error{
      .code = ErrorCode::bad_type,
      .message = "the field \"" + std::string(name) + "\" holds another type"};
}

Error missing_index(std::string_view name, std::int32_t index) {
  return Error{.code = ErrorCode::out_of_range,
               .message = "the field \"" + std::string(name) +
                          "\" has no item " + std::to_string(index)};
}

template <typename F>
bool same_bits(F a, F b) {
  return std::bit_cast<
             std::conditional_t<sizeof(F) == 4, std::uint32_t, std::uint64_t>>(
             a) ==
         std::bit_cast<
             std::conditional_t<sizeof(F) == 4, std::uint32_t, std::uint64_t>>(
             b);
}

// Whether two items of the same field type are equal: floats by their bits
// (NaN equals NaN), nested messages with operator==.
template <typename Item>
bool same_item(const Item& a, const Item& b) {
  if (a.index() != b.index()) {
    return false;
  }
  return std::visit(
      [&](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        const T& other_value = std::get<T>(b);
        if constexpr (std::is_floating_point_v<T>) {
          return same_bits(value, other_value);
        } else if constexpr (std::is_same_v<T, gfx::Point>) {
          return same_bits(value.x, other_value.x) &&
                 same_bits(value.y, other_value.y);
        } else if constexpr (std::is_same_v<T, gfx::Rect>) {
          return same_bits(value.x0, other_value.x0) &&
                 same_bits(value.y0, other_value.y0) &&
                 same_bits(value.x1, other_value.x1) &&
                 same_bits(value.y1, other_value.y1);
        } else if constexpr (std::is_same_v<T, gfx::Size>) {
          return same_bits(value.w, other_value.w) &&
                 same_bits(value.h, other_value.h);
        } else if constexpr (std::is_same_v<T, gfx::Color>) {
          return same_bits(value.r, other_value.r) &&
                 same_bits(value.g, other_value.g) &&
                 same_bits(value.b, other_value.b) &&
                 same_bits(value.a, other_value.a);
        } else if constexpr (std::is_same_v<T,
                                            std::shared_ptr<const Message>>) {
          return *value == *other_value;
        } else {
          return value == other_value;
        }
      },
      a);
}

std::string code_text(TypeCode type) {
  const auto code = static_cast<std::uint32_t>(type);
  std::string text = "'";
  for (int shift = 24; shift >= 0; shift -= 8) {
    const auto c = static_cast<char>((code >> shift) & 0xff);
    text += c >= 0x20 && c < 0x7f ? c : '?';
  }
  return text + "'";
}

// Appends the text of the geometry value \a value (Point, Rect, Size or
// Color) to \a text.
template <typename T>
void append_geometry_text(std::string& text, const T& value) {
  if constexpr (std::is_same_v<T, gfx::Point>) {
    text += std::format(" ({:g} {:g})", static_cast<double>(value.x),
                        static_cast<double>(value.y));
  } else if constexpr (std::is_same_v<T, gfx::Rect>) {
    text += std::format(" [{:g} {:g} {:g} {:g}]", static_cast<double>(value.x0),
                        static_cast<double>(value.y0),
                        static_cast<double>(value.x1),
                        static_cast<double>(value.y1));
  } else if constexpr (std::is_same_v<T, gfx::Size>) {
    text += std::format(" {:g}x{:g}", static_cast<double>(value.w),
                        static_cast<double>(value.h));
  } else {
    text +=
        std::format(" ({:g} {:g} {:g} {:g})", static_cast<double>(value.r),
                    static_cast<double>(value.g), static_cast<double>(value.b),
                    static_cast<double>(value.a));
  }
}

// Appends the text of the nested message \a message to \a text, indented.
void append_nested_text(std::string& text, const Message& message) {
  const std::string nested = message.to_string();
  std::string indented;
  for (const char c : nested) {
    indented += c;
    if (c == '\n') {
      indented += "  ";
    }
  }
  text += " " + indented.substr(0, indented.size() - 2);
  text.pop_back();
}

// Appends the text of the item value \a value to \a text (to_string()).
// \a value in double quotes, as C writes a string: a quote, a backslash and
// the control characters escaped, so that a value with a quote or a line
// break cannot be taken for the next item or field. UTF-8 stays as it is.
void append_quoted_text(std::string& text, std::string_view value) {
  text += " \"";
  for (const char c : value) {
    switch (c) {
      case '"':
        text += "\\\"";
        break;
      case '\\':
        text += "\\\\";
        break;
      case '\n':
        text += "\\n";
        break;
      case '\r':
        text += "\\r";
        break;
      case '\t':
        text += "\\t";
        break;
      default:
        if (const auto byte = static_cast<unsigned char>(c);
            byte < 0x20 || byte == 0x7f) {
          text += std::format("\\x{:02x}", byte);
        } else {
          text += c;
        }
        break;
    }
  }
  text += '"';
}

template <typename T>
void append_value_text(std::string& text, const T& value) {
  if constexpr (std::is_same_v<T, bool>) {
    text += value ? " true" : " false";
  } else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
    text += std::format(" {}", static_cast<std::int64_t>(value));
  } else if constexpr (std::is_unsigned_v<T>) {
    text += std::format(" {}", static_cast<std::uint64_t>(value));
  } else if constexpr (std::is_floating_point_v<T>) {
    text += std::format(" {:g}", static_cast<double>(value));
  } else if constexpr (std::is_same_v<T, std::string>) {
    append_quoted_text(text, value);
  } else if constexpr (std::is_same_v<T, gfx::Point> ||
                       std::is_same_v<T, gfx::Rect> ||
                       std::is_same_v<T, gfx::Size> ||
                       std::is_same_v<T, gfx::Color>) {
    append_geometry_text(text, value);
  } else if constexpr (std::is_same_v<T, const void*>) {
    text += std::format(" {}", value);
  } else if constexpr (std::is_same_v<T, layout::Alignment>) {
    text += std::format(" ({} {})", static_cast<int>(value.horizontal),
                        static_cast<int>(value.vertical));
  } else if constexpr (std::is_same_v<T, Messenger>) {
    text += value.is_valid() ? " messenger" : " invalid messenger";
  } else if constexpr (std::is_same_v<T, std::shared_ptr<const Message>>) {
    append_nested_text(text, *value);
  } else {
    text += " " + std::to_string(value.size()) + " bytes";
  }
}

}  // namespace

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
                     "a field of type " + code_text(field.type));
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

Message::Message() = default;

Message::Message(std::uint32_t command) : what(command) {}

Message::Message(const Message& other)
    : what(other.what),
      fields_(other.fields_),
      drop_point_(other.drop_point_),
      drop_offset_(other.drop_offset_),
      current_specifier_(other.current_specifier_),
      platform_event_(other.platform_event_),
      from_remote_(other.from_remote_) {}

Message::Message(Message&& other) noexcept = default;

Message::~Message() = default;

Message& Message::operator=(const Message& other) {
  if (this != &other) {
    what = other.what;
    fields_ = other.fields_;
    delivery_.reset();
    drop_point_ = other.drop_point_;
    drop_offset_ = other.drop_offset_;
    current_specifier_ = other.current_specifier_;
    platform_event_ = other.platform_event_;
    from_remote_ = other.from_remote_;
  }
  return *this;
}

Message& Message::operator=(Message&& other) noexcept = default;

bool Message::was_dropped() const { return drop_point_.has_value(); }

gfx::Point Message::drop_point(gfx::Point* offset) const {
  if (offset != nullptr) {
    *offset = drop_point_.has_value() ? drop_offset_ : gfx::Point{0, 0};
  }
  return drop_point_.value_or(gfx::Point{0, 0});
}

bool Message::was_delivered() const {
  return delivery_ != nullptr && delivery_->delivered;
}

bool Message::is_source_waiting() const {
  return delivery_ != nullptr && delivery_->reply != nullptr &&
         delivery_->reply->is_waiting();
}

bool Message::is_reply() const {
  return delivery_ != nullptr && delivery_->is_reply;
}

const Message* Message::previous() const {
  return delivery_ != nullptr ? delivery_->previous.get() : nullptr;
}

bool Message::is_source_remote() const { return from_remote_; }

bool Message::is_system() const {
  // Haiku's rule (the Be Book: '_' and capital letters for Be's codes)
  const auto at = [this](int shift) {
    return static_cast<char>((what >> shift) & 0xff);
  };
  const auto upper = [](char c) { return c >= 'A' && c <= 'Z'; };
  return at(24) == '_' && upper(at(16)) && upper(at(8)) && upper(at(0));
}

std::expected<std::size_t, Error> Message::flattened_size() const {
  std::expected<std::vector<std::byte>, Error> bytes = flatten();
  if (!bytes.has_value()) {
    return std::unexpected(bytes.error());
  }
  return bytes->size();
}

Messenger Message::return_address() const {
  if (delivery_ == nullptr || delivery_->reply == nullptr) {
    return {};
  }
  return delivery_->reply->reply_to;
}

std::expected<void, Error> Message::send_reply(const Message& reply) {
  details::ReplyToken* token =
      delivery_ != nullptr ? delivery_->reply.get() : nullptr;
  // answered already comes first: an answered token waits no more, and
  // without a reply address it would look like nobody to reply to
  // (MessengerTest.SynchronousSendWaitsForTheReply)
  if (token != nullptr && token->is_answered()) {
    return failure(ErrorCode::invalid_argument,
                   "the message was answered already");
  }
  const bool waiting = token != nullptr && token->is_waiting();
  if (token == nullptr || (!waiting && !token->reply_to.is_valid())) {
    return failure(ErrorCode::not_found, "nobody to reply to");
  }
  (void)token->answer();

  auto answer = std::make_unique<Message>(reply);
  answer->delivery_ = std::make_unique<details::MessageDelivery>();
  answer->delivery_->is_reply = true;
  // Haiku adds the field "_previous_"; here it travels beside the fields
  answer->delivery_->previous = std::make_shared<const Message>(*this);
  if (waiting) {
    const std::shared_ptr<details::ReplyWaiter> waiter = token->waiter.lock();
    if (waiter == nullptr) {
      return failure(ErrorCode::not_found, "the sender stopped waiting");
    }
    waiter->deliver(std::move(*answer));
    return {};
  }
  answer->delivery_->handler_token = token->reply_to.token_;
  return token->reply_to.send(std::move(answer));
}

std::expected<void, Error> Message::send_reply(std::uint32_t command) {
  return send_reply(Message(command));
}

bool Message::operator==(const Message& other) const {
  if (what != other.what || fields_.size() != other.fields_.size()) {
    return false;
  }
  for (std::size_t f = 0; f < fields_.size(); f++) {
    const Field& a = fields_[f];
    const Field& b = other.fields_[f];
    if (a.name != b.name || a.type != b.type ||
        a.items.size() != b.items.size()) {
      return false;
    }
    for (std::size_t i = 0; i < a.items.size(); i++) {
      if (!same_item(a.items[i], b.items[i])) {
        return false;
      }
    }
  }
  return true;
}

namespace {

// The field named \a name in \a fields, const or not; nullptr if there is
// none.
template <typename Fields>
auto* field_named(Fields& fields, std::string_view name) {
  const auto field = std::ranges::find_if(
      fields, [&](const auto& candidate) { return candidate.name == name; });
  return field != fields.end() ? &*field : nullptr;
}

}  // namespace

Message::Field* Message::find_field(std::string_view name) {
  return field_named(fields_, name);
}

const Message::Field* Message::find_field(std::string_view name) const {
  return field_named(fields_, name);
}

std::int32_t Message::count_names(TypeCode type) const {
  return static_cast<std::int32_t>(std::count_if(
      fields_.begin(), fields_.end(),
      [&](const Field& field) { return matches(type, field.type); }));
}

bool Message::is_empty() const { return fields_.empty(); }

void Message::make_empty() {
  fields_.clear();
  current_specifier_ = -1;
}

std::vector<FieldInfo> Message::fields(TypeCode type) const {
  std::vector<FieldInfo> fields;
  for (const Field& field : fields_) {
    if (matches(type, field.type)) {
      fields.push_back({field.name, field.type,
                        static_cast<std::int32_t>(field.items.size())});
    }
  }
  return fields;
}

std::expected<FieldInfo, Error> Message::get_info(std::string_view name) const {
  const Field* field = find_field(name);
  if (field == nullptr) {
    return std::unexpected(missing_field(name));
  }
  return FieldInfo{.name = field->name,
                   .type = field->type,
                   .count = static_cast<std::int32_t>(field->items.size())};
}

bool Message::has_data(std::string_view name, TypeCode type,
                       std::int32_t index) const {
  const Field* field = find_field(name);
  return field != nullptr && matches(type, field->type) && index >= 0 &&
         static_cast<std::size_t>(index) < field->items.size();
}

std::expected<void, Error> Message::remove_name(std::string_view name) {
  const auto field = std::ranges::find_if(
      fields_, [&](const Field& candidate) { return candidate.name == name; });
  if (field == fields_.end()) {
    return std::unexpected(missing_field(name));
  }
  fields_.erase(field);
  return {};
}

std::expected<void, Error> Message::remove_data(std::string_view name,
                                                std::int32_t index) {
  Field* field = find_field(name);
  if (field == nullptr) {
    return std::unexpected(missing_field(name));
  }
  if (index < 0 || static_cast<std::size_t>(index) >= field->items.size()) {
    return std::unexpected(missing_index(name, index));
  }
  field->items.erase(field->items.begin() + index);
  if (field->items.empty()) {
    // by its place: \a name may be a view into the item that just went
    // (MessageTest.ANameMayBeAViewIntoTheMessage)
    std::erase_if(fields_, [field](const Field& candidate) {
      return &candidate == field;
    });
  }
  return {};
}

std::expected<void, Error> Message::rename(std::string_view old_name,
                                           std::string_view new_name) {
  Field* field = find_field(old_name);
  if (field == nullptr) {
    return std::unexpected(missing_field(old_name));
  }
  if (new_name.empty()) {
    return failure(ErrorCode::invalid_argument, "the new name is empty");
  }
  if (new_name != old_name && find_field(new_name) != nullptr) {
    // NewGUI: its own code, as Haiku's B_NAME_IN_USE (ADR-138)
    return failure(ErrorCode::already_exists, "the new name is taken");
  }
  field->name = new_name;
  return {};
}

template <typename T>
std::expected<void, Error> Message::add(std::string_view name, TypeCode type,
                                        T value) {
  if (name.empty()) {
    return failure(ErrorCode::invalid_argument, "empty field name");
  }
  Field* field = find_field(name);
  if (field == nullptr) {
    fields_.push_back({std::string(name), type, {}});
    field = &fields_.back();
  } else if (field->type != type) {
    return std::unexpected(wrong_type(name));
  }
  field->items.emplace_back(std::move(value));
  return {};
}

template <typename T>
std::expected<const T*, Error> Message::find(std::string_view name,
                                             TypeCode type,
                                             std::int32_t index) const {
  const Field* field = find_field(name);
  if (field == nullptr) {
    return std::unexpected(missing_field(name));
  }
  if (!matches(type, field->type)) {
    return std::unexpected(wrong_type(name));
  }
  if (index < 0 || static_cast<std::size_t>(index) >= field->items.size()) {
    return std::unexpected(missing_index(name, index));
  }
  const T* value =
      std::get_if<T>(&field->items[static_cast<std::size_t>(index)]);
  if (value == nullptr) {
    return std::unexpected(wrong_type(name));
  }
  return value;
}

template <typename T>
std::expected<void, Error> Message::replace(std::string_view name,
                                            TypeCode type, std::int32_t index,
                                            T value) {
  Field* field = find_field(name);
  if (field == nullptr) {
    return std::unexpected(missing_field(name));
  }
  if (field->type != type) {
    return std::unexpected(wrong_type(name));
  }
  if (index < 0 || static_cast<std::size_t>(index) >= field->items.size()) {
    return std::unexpected(missing_index(name, index));
  }
  field->items[static_cast<std::size_t>(index)] = std::move(value);
  return {};
}

namespace {

// The conversions between what the typed methods take or give (ToStored,
// ToOut) and what the message stores.
template <typename T>
T same(const T& value) {
  return value;
}

std::string stored_string(std::string_view value) { return std::string(value); }

std::string_view string_view_of(const std::string& value) { return value; }

std::shared_ptr<const Message> shared_message(const Message& value) {
  return std::make_shared<const Message>(value);
}

Message message_copy(const std::shared_ptr<const Message>& value) {
  return *value;
}

}  // namespace

// The typed methods of one type: Add, Find, Get, Replace (twice), Has.
// Stored is the type the items have in the message, Out what Find returns.
#define LIBNGUI_MESSAGE_TYPED(Name, Param, Stored, Out, ToStored, ToOut)      \
  std::expected<void, Error> Message::add_##Name(std::string_view name,       \
                                                 Param value) {               \
    return add<Stored>(name, type_of<Stored>(), ToStored(value));             \
  }                                                                           \
                                                                              \
  std::expected<Out, Error> Message::find_##Name(std::string_view name,       \
                                                 std::int32_t index) const {  \
    using StoredType = Stored;                                                \
    const std::expected<const StoredType*, Error> found =                     \
        find<StoredType>(name, type_of<StoredType>(), index);                 \
    if (!found.has_value()) return std::unexpected(found.error());            \
    return ToOut(**found);                                                    \
  }                                                                           \
                                                                              \
  std::expected<void, Error> Message::replace_##Name(std::string_view name,   \
                                                     Param value) {           \
    return replace<Stored>(name, type_of<Stored>(), 0, ToStored(value));      \
  }                                                                           \
                                                                              \
  std::expected<void, Error> Message::replace_##Name(                         \
      std::string_view name, std::int32_t index, Param value) {               \
    return replace<Stored>(name, type_of<Stored>(), index, ToStored(value));  \
  }                                                                           \
                                                                              \
  bool Message::has_##Name(std::string_view name, std::int32_t index) const { \
    return find<Stored>(name, type_of<Stored>(), index).has_value();          \
  }

#define LIBNGUI_MESSAGE_GET(Name, Param, Out)                                 \
  Out Message::get_##Name(std::string_view name, Param default_value) const { \
    return find_##Name(name).value_or(default_value);                         \
  }

LIBNGUI_MESSAGE_TYPED(bool, bool, bool, bool, same, same)
LIBNGUI_MESSAGE_GET(bool, bool, bool)
LIBNGUI_MESSAGE_TYPED(int8, std::int8_t, std::int8_t, std::int8_t, same, same)
LIBNGUI_MESSAGE_GET(int8, std::int8_t, std::int8_t)
LIBNGUI_MESSAGE_TYPED(uint8, std::uint8_t, std::uint8_t, std::uint8_t, same,
                      same)
LIBNGUI_MESSAGE_GET(uint8, std::uint8_t, std::uint8_t)
LIBNGUI_MESSAGE_TYPED(int16, std::int16_t, std::int16_t, std::int16_t, same,
                      same)
LIBNGUI_MESSAGE_GET(int16, std::int16_t, std::int16_t)
LIBNGUI_MESSAGE_TYPED(uint16, std::uint16_t, std::uint16_t, std::uint16_t, same,
                      same)
LIBNGUI_MESSAGE_GET(uint16, std::uint16_t, std::uint16_t)
LIBNGUI_MESSAGE_TYPED(int32, std::int32_t, std::int32_t, std::int32_t, same,
                      same)
LIBNGUI_MESSAGE_GET(int32, std::int32_t, std::int32_t)
LIBNGUI_MESSAGE_TYPED(uint32, std::uint32_t, std::uint32_t, std::uint32_t, same,
                      same)
LIBNGUI_MESSAGE_GET(uint32, std::uint32_t, std::uint32_t)
LIBNGUI_MESSAGE_TYPED(int64, std::int64_t, std::int64_t, std::int64_t, same,
                      same)
LIBNGUI_MESSAGE_GET(int64, std::int64_t, std::int64_t)
LIBNGUI_MESSAGE_TYPED(uint64, std::uint64_t, std::uint64_t, std::uint64_t, same,
                      same)
LIBNGUI_MESSAGE_GET(uint64, std::uint64_t, std::uint64_t)
LIBNGUI_MESSAGE_TYPED(float, float, float, float, same, same)
LIBNGUI_MESSAGE_GET(float, float, float)
LIBNGUI_MESSAGE_TYPED(double, double, double, double, same, same)
LIBNGUI_MESSAGE_GET(double, double, double)
LIBNGUI_MESSAGE_TYPED(pointer, const void*, const void*, const void*, same,
                      same)
LIBNGUI_MESSAGE_GET(pointer, const void*, const void*)

LIBNGUI_MESSAGE_TYPED(string, std::string_view, std::string, std::string_view,
                      stored_string, string_view_of)
LIBNGUI_MESSAGE_GET(string, std::string_view, std::string_view)

LIBNGUI_MESSAGE_TYPED(point, const gfx::Point&, gfx::Point, gfx::Point, same,
                      same)
LIBNGUI_MESSAGE_GET(point, const gfx::Point&, gfx::Point)
LIBNGUI_MESSAGE_TYPED(rect, const gfx::Rect&, gfx::Rect, gfx::Rect, same, same)
LIBNGUI_MESSAGE_GET(rect, const gfx::Rect&, gfx::Rect)
LIBNGUI_MESSAGE_TYPED(size, const gfx::Size&, gfx::Size, gfx::Size, same, same)
LIBNGUI_MESSAGE_GET(size, const gfx::Size&, gfx::Size)
LIBNGUI_MESSAGE_TYPED(color, const gfx::Color&, gfx::Color, gfx::Color, same,
                      same)
LIBNGUI_MESSAGE_GET(color, const gfx::Color&, gfx::Color)

LIBNGUI_MESSAGE_TYPED(message, const Message&, std::shared_ptr<const Message>,
                      Message, shared_message, message_copy)
LIBNGUI_MESSAGE_GET(message, const Message&, Message)

LIBNGUI_MESSAGE_TYPED(alignment, const layout::Alignment&, layout::Alignment,
                      layout::Alignment, same, same)
LIBNGUI_MESSAGE_GET(alignment, const layout::Alignment&, layout::Alignment)
LIBNGUI_MESSAGE_TYPED(messenger, const Messenger&, Messenger, Messenger, same,
                      same)
LIBNGUI_MESSAGE_GET(messenger, const Messenger&, Messenger)

// Haiku's Set...(): item 0 replaced, or added where there is no such field
#define LIBNGUI_MESSAGE_SET(Name, Param)                                 \
  std::expected<void, Error> Message::set_##Name(std::string_view name,  \
                                                 Param value) {          \
    if (find_field(name) != nullptr) return replace_##Name(name, value); \
    return add_##Name(name, value);                                      \
  }

LIBNGUI_MESSAGE_SET(bool, bool)
LIBNGUI_MESSAGE_SET(int8, std::int8_t)
LIBNGUI_MESSAGE_SET(uint8, std::uint8_t)
LIBNGUI_MESSAGE_SET(int16, std::int16_t)
LIBNGUI_MESSAGE_SET(uint16, std::uint16_t)
LIBNGUI_MESSAGE_SET(int32, std::int32_t)
LIBNGUI_MESSAGE_SET(uint32, std::uint32_t)
LIBNGUI_MESSAGE_SET(int64, std::int64_t)
LIBNGUI_MESSAGE_SET(uint64, std::uint64_t)
LIBNGUI_MESSAGE_SET(float, float)
LIBNGUI_MESSAGE_SET(double, double)
LIBNGUI_MESSAGE_SET(string, std::string_view)
LIBNGUI_MESSAGE_SET(point, const gfx::Point&)
LIBNGUI_MESSAGE_SET(rect, const gfx::Rect&)
LIBNGUI_MESSAGE_SET(size, const gfx::Size&)
LIBNGUI_MESSAGE_SET(color, const gfx::Color&)
LIBNGUI_MESSAGE_SET(pointer, const void*)
LIBNGUI_MESSAGE_SET(alignment, const layout::Alignment&)
// NewGUI: Haiku has neither (API consistency analysis 2026-12-16T15-02-14,
// finding 81)
LIBNGUI_MESSAGE_SET(message, const Message&)
LIBNGUI_MESSAGE_SET(messenger, const Messenger&)

#undef LIBNGUI_MESSAGE_SET

#undef LIBNGUI_MESSAGE_GET
#undef LIBNGUI_MESSAGE_TYPED

std::expected<void, Error> Message::add_data(std::string_view name,
                                             TypeCode type,
                                             std::span<const std::byte> data) {
  if (type == TypeCode::any || is_typed(type)) {
    return failure(ErrorCode::bad_type, code_text(type) + " has typed methods");
  }
  return add(name, type, std::vector<std::byte>(data.begin(), data.end()));
}

std::expected<std::span<const std::byte>, Error> Message::find_data(
    std::string_view name, TypeCode type, std::int32_t index) const {
  const std::expected<const std::vector<std::byte>*, Error> found =
      find<std::vector<std::byte>>(name, type, index);
  if (!found.has_value()) {
    return std::unexpected(found.error());
  }
  return std::span<const std::byte>(**found);
}

std::expected<void, Error> Message::replace_data(
    std::string_view name, TypeCode type, std::int32_t index,
    std::span<const std::byte> data) {
  if (type == TypeCode::any || is_typed(type)) {
    return failure(ErrorCode::bad_type, code_text(type) + " has typed methods");
  }
  return replace(name, type, index,
                 std::vector<std::byte>(data.begin(), data.end()));
}

std::expected<void, Error> Message::set_data(std::string_view name,
                                             TypeCode type,
                                             std::span<const std::byte> data) {
  if (find_field(name) != nullptr) {
    return replace_data(name, type, 0, data);
  }
  return add_data(name, type, data);
}

std::expected<void, Error> Message::add_strings(
    std::string_view name, std::span<const std::string> strings) {
  // NewGUI: a copy, since \a name may be a view into an item of this field,
  // and the first string added may move the items
  const std::string field_name(name);
  for (const std::string& string : strings) {
    if (std::expected<void, Error> added = add_string(field_name, string);
        !added.has_value()) {
      return added;
    }
  }
  return {};
}

std::expected<std::vector<std::string>, Error> Message::find_strings(
    std::string_view name) const {
  const Field* field = find_field(name);
  if (field == nullptr) {
    return std::unexpected(missing_field(name));
  }
  if (field->type != TypeCode::string) {
    return std::unexpected(wrong_type(name));
  }
  std::vector<std::string> strings;
  strings.reserve(field->items.size());
  for (const Item& item : field->items) {
    strings.push_back(std::get<std::string>(item));
  }
  return strings;
}

std::vector<std::string> Message::get_strings(
    std::string_view name, std::span<const std::string> default_value) const {
  return find_strings(name).value_or(
      std::vector<std::string>(default_value.begin(), default_value.end()));
}

std::expected<void, Error> Message::set_strings(
    std::string_view name, std::span<const std::string> strings) {
  Field* field = find_field(name);
  if (field == nullptr) {
    return add_strings(name, strings);
  }
  if (field->type != TypeCode::string) {
    return std::unexpected(wrong_type(name));
  }
  // NewGUI: the field stays and gets the new items; removed and added
  // anew, its old strings went first, and \a name may be a view into one
  // of them (MessageTest.ANameMayBeAViewIntoTheMessage)
  if (strings.empty()) {
    std::erase_if(fields_, [field](const Field& candidate) {
      return &candidate == field;
    });
    return {};
  }
  std::vector<Item> items;
  items.reserve(strings.size());
  for (const std::string& string : strings) {
    items.emplace_back(string);
  }
  field->items = std::move(items);
  return {};
}

bool Message::has_same_data(const Message& other, bool ignore_field_order,
                            bool deep) const {
  if (this == &other) {
    return true;
  }
  if (fields_.size() != other.fields_.size()) {
    return false;
  }
  for (std::size_t f = 0; f < fields_.size(); f++) {
    const Field& field = fields_[f];
    const Field* other_field =
        ignore_field_order ? other.find_field(field.name) : &other.fields_[f];
    if (other_field == nullptr || other_field->name != field.name ||
        other_field->type != field.type ||
        other_field->items.size() != field.items.size()) {
      return false;
    }
    for (std::size_t i = 0; i < field.items.size(); i++) {
      const auto* nested =
          std::get_if<std::shared_ptr<const Message>>(&field.items[i]);
      if (deep && nested != nullptr) {
        const auto& other_nested =
            std::get<std::shared_ptr<const Message>>(other_field->items[i]);
        if (!(*nested)->has_same_data(*other_nested, ignore_field_order,
                                      deep)) {
          return false;
        }
        continue;
      }
      if (!same_item(field.items[i], other_field->items[i])) {
        return false;
      }
    }
  }
  return true;
}

std::expected<void, Error> Message::append(const Message& other) {
  // copied first: \a other may be this message
  const std::vector<Field> fields = other.fields_;
  // NewGUI: all or nothing (ADR-138), so every field is checked before the
  // first is added (Haiku keeps the items before the field that fails)
  for (const Field& field : fields) {
    if (const Field* own = find_field(field.name);
        own != nullptr && own->type != field.type) {
      return std::unexpected(wrong_type(field.name));
    }
  }
  for (const Field& field : fields) {
    Field* own = find_field(field.name);
    if (own == nullptr) {
      fields_.push_back(field);
      continue;
    }
    own->items.insert(own->items.end(), field.items.begin(), field.items.end());
  }
  return {};
}

void Message::print_to_stream() const {
  std::fputs(to_string().c_str(), stdout);
  std::fflush(stdout);
}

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
  // a new scripting message: its last specifier is the current one
  if (message.has_value()) {
    const Field* specifiers = message->find_field(specifier_field);
    if (specifiers != nullptr && specifiers->type == TypeCode::message) {
      message->current_specifier_ =
          static_cast<std::int32_t>(specifiers->items.size()) - 1;
    }
  }
  return message;
}

// Ported from Haiku: src/kits/app/Message.cpp (commit b1d497bb69).

std::expected<void, Error> Message::add_specifier(std::string_view property) {
  if (property.empty()) {
    return failure(ErrorCode::invalid_argument, "a specifier needs a property");
  }
  Message message(direct_specifier);
  (void)message.add_string(property_field, property);
  return add_specifier(message);
}

std::expected<void, Error> Message::add_specifier(std::string_view property,
                                                  std::int32_t index) {
  if (property.empty()) {
    return failure(ErrorCode::invalid_argument, "a specifier needs a property");
  }
  Message message(index_specifier);
  (void)message.add_string(property_field, property);
  (void)message.add_int32("index", index);
  return add_specifier(message);
}

std::expected<void, Error> Message::add_specifier(std::string_view property,
                                                  std::int32_t index,
                                                  std::int32_t range) {
  if (range < 0) {
    return failure(ErrorCode::invalid_argument, "a range must not be negative");
  }
  if (property.empty()) {
    return failure(ErrorCode::invalid_argument, "a specifier needs a property");
  }
  Message message(range_specifier);
  (void)message.add_string(property_field, property);
  (void)message.add_int32("index", index);
  (void)message.add_int32("range", range);
  return add_specifier(message);
}

std::expected<void, Error> Message::add_specifier(std::string_view property,
                                                  std::string_view name) {
  if (property.empty()) {
    return failure(ErrorCode::invalid_argument, "a specifier needs a property");
  }
  Message message(name_specifier);
  (void)message.add_string(property_field, property);
  // NOLINTNEXTLINE(readability-suspicious-call-argument): name is the value
  (void)message.add_string(name_field, name);
  return add_specifier(message);
}

std::expected<void, Error> Message::add_specifier(const Message& specifier) {
  if (auto added = add_message(specifier_field, specifier); !added) {
    return added;
  }
  current_specifier_++;
  return {};
}

std::expected<void, Error> Message::set_current_specifier(std::int32_t index) {
  const Field* specifiers = find_field(specifier_field);
  if (index < 0 || specifiers == nullptr ||
      std::cmp_greater_equal(index, specifiers->items.size())) {
    return failure(ErrorCode::out_of_range, "no such specifier");
  }
  current_specifier_ = index;
  return {};
}

std::expected<Specifier, Error> Message::get_current_specifier() const {
  if (current_specifier_ < 0 || !was_delivered()) {
    return failure(ErrorCode::bad_script_syntax, "no specifier to resolve");
  }
  auto specifier = find_message(specifier_field, current_specifier_);
  if (!specifier.has_value()) {
    return failure(ErrorCode::bad_script_syntax, "no specifier to resolve");
  }
  const auto property = specifier->find_string(property_field);
  if (!property.has_value()) {
    return failure(ErrorCode::bad_script_syntax,
                   "the specifier names no property");
  }
  const std::string name(*property);
  const std::uint32_t form = specifier->what;
  return Specifier{.index = current_specifier_,
                   .specifier = std::move(*specifier),
                   .form = form,
                   .property = name};
}

std::int32_t Message::current_specifier_index() const {
  return current_specifier_;
}

bool Message::has_specifiers() const {
  return find_field(specifier_field) != nullptr;
}

std::expected<void, Error> Message::pop_specifier() {
  if (current_specifier_ < 0 || !was_delivered()) {
    // NewGUI: bad_script_syntax as get_current_specifier() (Haiku:
    // B_BAD_VALUE; ADR-138)
    return failure(ErrorCode::bad_script_syntax, "no specifier to pop");
  }
  current_specifier_--;
  return {};
}

std::string Message::to_string() const {
  std::string text =
      "BMessage(" + code_text(static_cast<TypeCode>(what)) + ") {\n";
  for (const Field& field : fields_) {
    text += "  " + field.name + " " + code_text(field.type) + ":";
    for (const Item& item : field.items) {
      std::visit([&](const auto& value) { append_value_text(text, value); },
                 item);
    }
    text += "\n";
  }
  return text + "}\n";
}

}  // namespace ngui
