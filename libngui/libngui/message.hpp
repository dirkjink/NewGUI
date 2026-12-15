/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Message: typed, named fields sent between handlers.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>

namespace ngui::details {
struct MessageDelivery;
struct PlatformEventMark;
}  // namespace ngui::details

namespace ngui {
namespace remote::details {
struct RemoteSourceMark;
}

/// A four-character code, as Haiku writes 'LONG': four_char_code("LONG").
// NOLINTNEXTLINE(*-avoid-c-arrays): takes a string literal
constexpr std::uint32_t four_char_code(const char (&code)[5]) {
  return static_cast<std::uint32_t>(static_cast<unsigned char>(code[0])) << 24 |
         static_cast<std::uint32_t>(static_cast<unsigned char>(code[1])) << 16 |
         static_cast<std::uint32_t>(static_cast<unsigned char>(code[2])) << 8 |
         static_cast<std::uint32_t>(static_cast<unsigned char>(code[3]));
}

/// The type of a message field (Haiku's type_code and B_*_TYPE). Any other
/// value is an application's own type for add_data().
enum class TypeCode : std::uint32_t {
  any = four_char_code("ANYT"),  ///< B_ANY_TYPE: matches every type in queries.
  boolean = four_char_code("BOOL"),  ///< B_BOOL_TYPE
  int8 = four_char_code("BYTE"),     ///< B_INT8_TYPE
  uint8 = four_char_code("UBYT"),    ///< B_UINT8_TYPE
  int16 = four_char_code("SHRT"),    ///< B_INT16_TYPE
  uint16 = four_char_code("USHT"),   ///< B_UINT16_TYPE
  int32 = four_char_code("LONG"),    ///< B_INT32_TYPE
  uint32 = four_char_code("ULNG"),   ///< B_UINT32_TYPE
  int64 = four_char_code("LLNG"),    ///< B_INT64_TYPE
  uint64 = four_char_code("ULLG"),   ///< B_UINT64_TYPE
  float32 = four_char_code("FLOT"),  ///< B_FLOAT_TYPE
  float64 = four_char_code("DBLE"),  ///< B_DOUBLE_TYPE
  string = four_char_code("CSTR"),   ///< B_STRING_TYPE, UTF-8
  point = four_char_code("BPNT"),    ///< B_POINT_TYPE, as gfx::Point
  rect = four_char_code("RECT"),     ///< B_RECT_TYPE, as gfx::Rect (half-open)
  size = four_char_code("SIZE"),     ///< B_SIZE_TYPE, as gfx::Size
  /// gfx::Color, four floats; Haiku's 'RGBC' is rgb_color
  color = four_char_code("RGBF"),
  pointer = four_char_code("PNTR"),  ///< B_POINTER_TYPE, not flattenable
  /// B_MESSENGER_TYPE, as Messenger; not flattenable
  messenger = four_char_code("MSNG"),
  alignment = four_char_code("ALGN"),  ///< B_ALIGNMENT_TYPE, as Alignment
  message = four_char_code("MSGG"),    ///< B_MESSAGE_TYPE
  /// B_MIME_TYPE: data named by its MIME type (clipboard, drag and drop)
  mime = four_char_code("MIME"),
  raw = four_char_code("RAWT")  ///< B_RAW_TYPE: bytes without a meaning
};

/// \name Specifier forms
/// The `what` of a specifier (scripting, specification 20.7): how a property
/// is named. Forms above specifiers_end are the application's.
/// \{

/// The property itself (B_DIRECT_SPECIFIER).
inline constexpr std::uint32_t direct_specifier = 1;
/// An item by the int32 "index" (B_INDEX_SPECIFIER).
inline constexpr std::uint32_t index_specifier = 2;
/// An item by "index" from the end (B_REVERSE_INDEX_SPECIFIER).
inline constexpr std::uint32_t reverse_index_specifier = 3;
/// Items "index" on, "range" of them (B_RANGE_SPECIFIER).
inline constexpr std::uint32_t range_specifier = 4;
/// As range_specifier, from the end (B_REVERSE_RANGE_SPECIFIER).
inline constexpr std::uint32_t reverse_range_specifier = 5;
/// An item by the string "name" (B_NAME_SPECIFIER).
inline constexpr std::uint32_t name_specifier = 6;
/// An item by its int32 "id" (B_ID_SPECIFIER).
inline constexpr std::uint32_t id_specifier = 7;
/// The last form of the toolkit (B_SPECIFIERS_END).
inline constexpr std::uint32_t specifiers_end = 128;
/// \}

struct Specifier;

/// What a field of a Message holds.
struct FieldInfo {
  std::string name;    ///< The field name.
  TypeCode type;       ///< The type of all its items.
  std::int32_t count;  ///< The number of items, at least 1.

  /// All three equal.
  bool operator==(const FieldInfo& other) const = default;
};

/// A message (module G2): a command `what` and named fields, each a list of
///    items of one type, as Haiku's BMessage. Messages travel between loopers
///    (G3), and, flattened, to the clipboard, through drag and drop and to
///    remote control (specification 20.7).
///
///    Differences to Haiku:
///    - Results are std::expected: not_found for a missing field
///   (B_NAME_NOT_FOUND), out_of_range for a missing index (B_BAD_INDEX),
/// bad_type for an item of another type (B_BAD_TYPE), invalid_argument for an
/// empty name.
///    - Strings are std::string_view in and out. Find results that are views
///      (find_string(), find_data()) stay valid until the message changes.
///    - Geometry and color are gfx::Point, Rect (half-open), Size and Color.
///    - add_data() takes only types without a typed method of their own; the
///      typed methods are the only way to the built-in types.
///    - flatten() writes a format of NewGUI's own, not Haiku's: versioned,
///      little-endian, canonical (equal messages give equal bytes), with the
///      fields in the order they were added. Pointer and messenger fields
///      cannot be flattened.
///    - A copy of a message carries no delivery: it is not a reply and owes
///      none. To reply later, keep the delivered message itself
///      (Looper::detach_current_message()).
///    - The specifiers of scripting (specification 20.7) are the messages of
///    the
///      field "specifiers"; the current one is not flattened: a message read
///      from flatten() output starts at its last specifier, as a new one does.
class LIBNGUI_EXPORT Message {
 public:
  /// The command, e.g. four_char_code("_QRQ").
  std::uint32_t what = 0;

  /// An empty message with what 0.
  Message();
  /// An empty message with what = \a command.
  explicit Message(std::uint32_t command);

  /// A copy of what and the fields, without delivery.
  Message(const Message& other);
  /// Takes everything, the delivery included.
  Message(Message&& other) noexcept;
  /// A waiting sender of an unanswered message gets msg_no_reply.
  ~Message();
  /// Copies what and the fields; the delivery is dropped.
  Message& operator=(const Message& other);
  /// Takes everything, the delivery included.
  Message& operator=(Message&& other) noexcept;

  /// Same what, same fields in the same order, equal items; floats compare by
  /// their bits, so that NaN equals itself.
  bool operator==(const Message& other) const;

  // Drag and drop

  /// It was dropped on a view: dragged in the application
  /// (View::drag_message()) or a file or text from another application (module
  /// P2).
  [[nodiscard]] bool was_dropped() const;
  /// Where it was dropped, on the screen; (0, 0) if it was not. \a offset gets
  /// the point of the drag's image under the mouse ((0, 0) for drags from other
  /// applications).
  gfx::Point drop_point(gfx::Point* offset = nullptr) const;

  // Delivery and replies

  /// It came through a looper's queue.
  [[nodiscard]] bool was_delivered() const;
  /// Its sender waits for a reply that is not sent yet.
  [[nodiscard]] bool is_source_waiting() const;
  /// It is a reply to another message.
  [[nodiscard]] bool is_reply() const;
  /// For a reply: a copy of the message it answers, as send_reply() was called
  /// on it; nullptr otherwise.
  [[nodiscard]] const Message* previous() const;
  /// It came from another process through remote control
  /// (Application::enable_remote_control()), or is a copy of such a message
  /// (Haiku: sent by another team).
  [[nodiscard]] bool is_source_remote() const;
  /// Its `what` is one of the toolkit's codes, as Haiku tells them: '_' and
  /// three capital letters (msg_quit_requested '_QRQ').
  [[nodiscard]] bool is_system() const;
  /// Where asynchronous replies go; invalid if nowhere.
  [[nodiscard]] Messenger return_address() const;
  /// Answers the sender, waiting or through its reply messenger. not_found if
  /// there is nobody to answer, invalid_argument if it was answered already
  /// (B_DUPLICATE_REPLY).
  std::expected<void, Error> send_reply(const Message& reply);
  /// As above, with an empty reply of \a command.
  std::expected<void, Error> send_reply(std::uint32_t command);

  // Specifiers (scripting, specification 20.7)

  /// Adds a direct_specifier for \a property; it becomes the current one.
  /// invalid_argument for an empty name.
  std::expected<void, Error> add_specifier(std::string_view property);
  /// Adds a index_specifier: item \a index of \a property.
  std::expected<void, Error> add_specifier(std::string_view property,
                                           std::int32_t index);
  /// Adds a range_specifier: \a range items of \a property from \a index on;
  /// invalid_argument for a negative range.
  std::expected<void, Error> add_specifier(std::string_view property,
                                           std::int32_t index,
                                           std::int32_t range);
  /// Adds a name_specifier: the item \a name of \a property.
  std::expected<void, Error> add_specifier(std::string_view property,
                                           std::string_view name);
  /// Adds \a specifier as it is, e.g. of a form of the application's; it
  /// becomes the current one.
  std::expected<void, Error> add_specifier(const Message& specifier);
  /// Makes specifier \a index the current one; out_of_range if there is none.
  std::expected<void, Error> set_current_specifier(std::int32_t index);
  /// The current specifier, for a handler resolving it. bad_script_syntax if
  /// the message was not delivered, has no current specifier (all popped) or
  /// the specifier names no property.
  [[nodiscard]] std::expected<Specifier, Error> get_current_specifier() const;
  /// The index of the current specifier; -1 if there is none (left to resolve).
  [[nodiscard]] std::int32_t current_specifier_index() const;
  /// Whether specifiers were added: a scripting message.
  [[nodiscard]] bool has_specifiers() const;
  /// A handler has resolved the current specifier; the one before becomes
  /// current. invalid_argument if the message was not delivered or none is
  /// left.
  std::expected<void, Error> pop_specifier();

  // Fields

  /// The number of fields of \a type.
  [[nodiscard]] std::int32_t count_names(TypeCode type = TypeCode::any) const;
  /// No fields.
  [[nodiscard]] bool is_empty() const;
  /// Removes all fields; what stays.
  void make_empty();
  /// The fields of \a type, in the order they were added.
  [[nodiscard]] std::vector<FieldInfo> fields(
      TypeCode type = TypeCode::any) const;
  /// The field \a name.
  [[nodiscard]] std::expected<FieldInfo, Error> get_info(
      std::string_view name) const;
  /// Whether field \a name has an item \a index of \a type.
  [[nodiscard]] bool has_data(std::string_view name,
                              TypeCode type = TypeCode::any,
                              std::int32_t index = 0) const;
  /// Removes field \a name with all its items.
  std::expected<void, Error> remove_name(std::string_view name);
  /// Removes item \a index; the field goes with its last item.
  std::expected<void, Error> remove_data(std::string_view name,
                                         std::int32_t index = 0);
  /// Renames a field; invalid_argument if \a newName is empty or taken.
  std::expected<void, Error> rename(std::string_view old_name,
                                    std::string_view new_name);

  // Typed items

  // Bool

  /// Appends a bool to field \a name.
  std::expected<void, Error> add_bool(std::string_view name, bool value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<bool, Error> find_bool(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] bool get_bool(std::string_view name, bool default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_bool(std::string_view name, bool value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_bool(std::string_view name,
                                          std::int32_t index, bool value);
  /// Whether field \a name holds a bool at \a index.
  [[nodiscard]] bool has_bool(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetBool()).
  std::expected<void, Error> set_bool(std::string_view name, bool value);

  // Int8

  /// Appends an int8 to field \a name.
  std::expected<void, Error> add_int8(std::string_view name, std::int8_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::int8_t, Error> find_int8(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int8_t get_int8(std::string_view name,
                                     std::int8_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_int8(std::string_view name,
                                          std::int8_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_int8(std::string_view name,
                                          std::int32_t index,
                                          std::int8_t value);
  /// Whether field \a name holds an int8 at \a index.
  [[nodiscard]] bool has_int8(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt8()).
  std::expected<void, Error> set_int8(std::string_view name, std::int8_t value);

  // uint8

  /// Appends a uint8 to field \a name.
  std::expected<void, Error> add_uint8(std::string_view name,
                                       std::uint8_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::uint8_t, Error> find_uint8(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint8_t get_uint8(std::string_view name,
                                       std::uint8_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_uint8(std::string_view name,
                                           std::uint8_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_uint8(std::string_view name,
                                           std::int32_t index,
                                           std::uint8_t value);
  /// Whether field \a name holds a uint8 at \a index.
  [[nodiscard]] bool has_uint8(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt8()).
  std::expected<void, Error> set_uint8(std::string_view name,
                                       std::uint8_t value);

  // Int16

  /// Appends an int16 to field \a name.
  std::expected<void, Error> add_int16(std::string_view name,
                                       std::int16_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::int16_t, Error> find_int16(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int16_t get_int16(std::string_view name,
                                       std::int16_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_int16(std::string_view name,
                                           std::int16_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_int16(std::string_view name,
                                           std::int32_t index,
                                           std::int16_t value);
  /// Whether field \a name holds an int16 at \a index.
  [[nodiscard]] bool has_int16(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt16()).
  std::expected<void, Error> set_int16(std::string_view name,
                                       std::int16_t value);

  // uint16

  /// Appends a uint16 to field \a name.
  std::expected<void, Error> add_uint16(std::string_view name,
                                        std::uint16_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::uint16_t, Error> find_uint16(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint16_t get_uint16(std::string_view name,
                                         std::uint16_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_uint16(std::string_view name,
                                            std::uint16_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_uint16(std::string_view name,
                                            std::int32_t index,
                                            std::uint16_t value);
  /// Whether field \a name holds a uint16 at \a index.
  [[nodiscard]] bool has_uint16(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt16()).
  std::expected<void, Error> set_uint16(std::string_view name,
                                        std::uint16_t value);

  // Int32

  /// Appends an int32 to field \a name.
  std::expected<void, Error> add_int32(std::string_view name,
                                       std::int32_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::int32_t, Error> find_int32(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int32_t get_int32(std::string_view name,
                                       std::int32_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_int32(std::string_view name,
                                           std::int32_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_int32(std::string_view name,
                                           std::int32_t index,
                                           std::int32_t value);
  /// Whether field \a name holds an int32 at \a index.
  [[nodiscard]] bool has_int32(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt32()).
  std::expected<void, Error> set_int32(std::string_view name,
                                       std::int32_t value);

  // uint32

  /// Appends a uint32 to field \a name.
  std::expected<void, Error> add_uint32(std::string_view name,
                                        std::uint32_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::uint32_t, Error> find_uint32(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint32_t get_uint32(std::string_view name,
                                         std::uint32_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_uint32(std::string_view name,
                                            std::uint32_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_uint32(std::string_view name,
                                            std::int32_t index,
                                            std::uint32_t value);
  /// Whether field \a name holds a uint32 at \a index.
  [[nodiscard]] bool has_uint32(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt32()).
  std::expected<void, Error> set_uint32(std::string_view name,
                                        std::uint32_t value);

  // Int64

  /// Appends an int64 to field \a name.
  std::expected<void, Error> add_int64(std::string_view name,
                                       std::int64_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::int64_t, Error> find_int64(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int64_t get_int64(std::string_view name,
                                       std::int64_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_int64(std::string_view name,
                                           std::int64_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_int64(std::string_view name,
                                           std::int32_t index,
                                           std::int64_t value);
  /// Whether field \a name holds an int64 at \a index.
  [[nodiscard]] bool has_int64(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt64()).
  std::expected<void, Error> set_int64(std::string_view name,
                                       std::int64_t value);

  // uint64

  /// Appends a uint64 to field \a name.
  std::expected<void, Error> add_uint64(std::string_view name,
                                        std::uint64_t value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::uint64_t, Error> find_uint64(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint64_t get_uint64(std::string_view name,
                                         std::uint64_t default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_uint64(std::string_view name,
                                            std::uint64_t value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_uint64(std::string_view name,
                                            std::int32_t index,
                                            std::uint64_t value);
  /// Whether field \a name holds a uint64 at \a index.
  [[nodiscard]] bool has_uint64(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt64()).
  std::expected<void, Error> set_uint64(std::string_view name,
                                        std::uint64_t value);

  // Float

  /// Appends a float to field \a name.
  std::expected<void, Error> add_float(std::string_view name, float value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<float, Error> find_float(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] float get_float(std::string_view name,
                                float default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_float(std::string_view name, float value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_float(std::string_view name,
                                           std::int32_t index, float value);
  /// Whether field \a name holds a float at \a index.
  [[nodiscard]] bool has_float(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetFloat()).
  std::expected<void, Error> set_float(std::string_view name, float value);

  // Double

  /// Appends a double to field \a name.
  std::expected<void, Error> add_double(std::string_view name, double value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<double, Error> find_double(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] double get_double(std::string_view name,
                                  double default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_double(std::string_view name,
                                            double value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_double(std::string_view name,
                                            std::int32_t index, double value);
  /// Whether field \a name holds a double at \a index.
  [[nodiscard]] bool has_double(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetDouble()).
  std::expected<void, Error> set_double(std::string_view name, double value);

  // String

  /// Appends a string to field \a name.
  std::expected<void, Error> add_string(std::string_view name,
                                        std::string_view value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<std::string_view, Error> find_string(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::string_view get_string(
      std::string_view name, std::string_view default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_string(std::string_view name,
                                            std::string_view value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_string(std::string_view name,
                                            std::int32_t index,
                                            std::string_view value);
  /// Whether field \a name holds a string at \a index.
  [[nodiscard]] bool has_string(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetString()).
  std::expected<void, Error> set_string(std::string_view name,
                                        std::string_view value);

  // Point

  /// Appends a point to field \a name.
  std::expected<void, Error> add_point(std::string_view name,
                                       const gfx::Point& value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<gfx::Point, Error> find_point(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Point get_point(std::string_view name,
                                     const gfx::Point& default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_point(std::string_view name,
                                           const gfx::Point& value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_point(std::string_view name,
                                           std::int32_t index,
                                           const gfx::Point& value);
  /// Whether field \a name holds a point at \a index.
  [[nodiscard]] bool has_point(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetPoint()).
  std::expected<void, Error> set_point(std::string_view name,
                                       const gfx::Point& value);

  // Rect

  /// Appends a rectangle to field \a name.
  std::expected<void, Error> add_rect(std::string_view name,
                                      const gfx::Rect& value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<gfx::Rect, Error> find_rect(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Rect get_rect(std::string_view name,
                                   const gfx::Rect& default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_rect(std::string_view name,
                                          const gfx::Rect& value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_rect(std::string_view name,
                                          std::int32_t index,
                                          const gfx::Rect& value);
  /// Whether field \a name holds a rectangle at \a index.
  [[nodiscard]] bool has_rect(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetRect()).
  std::expected<void, Error> set_rect(std::string_view name,
                                      const gfx::Rect& value);

  // Size

  /// Appends a size to field \a name.
  std::expected<void, Error> add_size(std::string_view name,
                                      const gfx::Size& value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<gfx::Size, Error> find_size(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Size get_size(std::string_view name,
                                   const gfx::Size& default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_size(std::string_view name,
                                          const gfx::Size& value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_size(std::string_view name,
                                          std::int32_t index,
                                          const gfx::Size& value);
  /// Whether field \a name holds a size at \a index.
  [[nodiscard]] bool has_size(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetSize()).
  std::expected<void, Error> set_size(std::string_view name,
                                      const gfx::Size& value);

  // Color

  /// Appends a color to field \a name.
  std::expected<void, Error> add_color(std::string_view name,
                                       const gfx::Color& value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<gfx::Color, Error> find_color(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Color get_color(std::string_view name,
                                     const gfx::Color& default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_color(std::string_view name,
                                           const gfx::Color& value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_color(std::string_view name,
                                           std::int32_t index,
                                           const gfx::Color& value);
  /// Whether field \a name holds a color at \a index.
  [[nodiscard]] bool has_color(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetColor()).
  std::expected<void, Error> set_color(std::string_view name,
                                       const gfx::Color& value);

  // Pointer

  /// Appends a pointer to field \a name.
  std::expected<void, Error> add_pointer(std::string_view name,
                                         const void* value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<const void*, Error> find_pointer(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  const void* get_pointer(std::string_view name,
                          const void* default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_pointer(std::string_view name,
                                             const void* value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_pointer(std::string_view name,
                                             std::int32_t index,
                                             const void* value);
  /// Whether field \a name holds a pointer at \a index.
  [[nodiscard]] bool has_pointer(std::string_view name,
                                 std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetPointer()).
  std::expected<void, Error> set_pointer(std::string_view name,
                                         const void* value);

  // Alignment

  /// Appends an alignment to field \a name.
  std::expected<void, Error> add_alignment(std::string_view name,
                                           const layout::Alignment& value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<layout::Alignment, Error> find_alignment(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] layout::Alignment get_alignment(
      std::string_view name, const layout::Alignment& default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_alignment(std::string_view name,
                                               const layout::Alignment& value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_alignment(std::string_view name,
                                               std::int32_t index,
                                               const layout::Alignment& value);
  /// Whether field \a name holds an alignment at \a index.
  [[nodiscard]] bool has_alignment(std::string_view name,
                                   std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field.
  std::expected<void, Error> set_alignment(std::string_view name,
                                           const layout::Alignment& value);

  // Messenger

  /// Appends a messenger to field \a name; such a field cannot be flattened.
  std::expected<void, Error> add_messenger(std::string_view name,
                                           const Messenger& value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<Messenger, Error> find_messenger(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  [[nodiscard]] Messenger get_messenger(std::string_view name,
                                        const Messenger& default_value) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_messenger(std::string_view name,
                                               const Messenger& value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_messenger(std::string_view name,
                                               std::int32_t index,
                                               const Messenger& value);
  /// Whether field \a name holds a messenger at \a index.
  [[nodiscard]] bool has_messenger(std::string_view name,
                                   std::int32_t index = 0) const;

  // Strings (Haiku's BStringList)

  /// Appends each of \a strings to field \a name.
  std::expected<void, Error> add_strings(std::string_view name,
                                         std::span<const std::string> strings);
  /// All strings of field \a name.
  [[nodiscard]] std::expected<std::vector<std::string>, Error> find_strings(
      std::string_view name) const;

  // Message

  /// Appends a message to field \a name.
  std::expected<void, Error> add_message(std::string_view name,
                                         const Message& value);
  /// Item \a index of field \a name.
  [[nodiscard]] std::expected<Message, Error> find_message(
      std::string_view name, std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name.
  std::expected<void, Error> replace_message(std::string_view name,
                                             const Message& value);
  /// Replaces item \a index of field \a name.
  std::expected<void, Error> replace_message(std::string_view name,
                                             std::int32_t index,
                                             const Message& value);
  /// Whether field \a name holds a message at \a index.
  [[nodiscard]] bool has_message(std::string_view name,
                                 std::int32_t index = 0) const;

  // Raw data of an application's own type

  /// Appends bytes of \a type; bad_type for Any and the types with typed
  /// methods.
  std::expected<void, Error> add_data(std::string_view name, TypeCode type,
                                      std::span<const std::byte> data);
  /// The bytes of item \a index; \a type may be Any.
  [[nodiscard]] std::expected<std::span<const std::byte>, Error> find_data(
      std::string_view name, TypeCode type, std::int32_t index = 0) const;
  /// Replaces the bytes of item \a index.
  std::expected<void, Error> replace_data(std::string_view name, TypeCode type,
                                          std::int32_t index,
                                          std::span<const std::byte> data);
  /// Replaces the bytes of item 0, or adds them if there is no such field
  /// (Haiku's SetData()).
  std::expected<void, Error> set_data(std::string_view name, TypeCode type,
                                      std::span<const std::byte> data);

  // Flattening

  /// The message as bytes; not_supported if it holds pointers or messengers,
  /// also in nested messages.
  [[nodiscard]] std::expected<std::vector<std::byte>, Error> flatten() const;
  /// The size of flatten()'s bytes; its error if it cannot flatten.
  [[nodiscard]] std::expected<std::size_t, Error> flattened_size() const;
  /// Replaces this message by the flattened one; bad_data if \a data is not
  /// exactly one, out_of_range beyond 64 levels of nesting. Unchanged on
  /// failure.
  std::expected<void, Error> unflatten(std::span<const std::byte> data);
  /// A new message from flatten() output.
  static std::expected<Message, Error> from_flattened(
      std::span<const std::byte> data);

  /// A readable listing for diagnostics.
  [[nodiscard]] std::string to_string() const;
  /// Writes to_string() to the standard output (Haiku's PrintToStream()).
  void print_to_stream() const;

  // Comparing and joining

  /// Whether both have the same fields with the same items, whatever their
  /// `what`: in any order with \a ignoreFieldOrder; nested messages compared
  /// with has_same_data() too with \a deep, else exactly (operator==).
  [[nodiscard]] bool has_same_data(const Message& other,
                                   bool ignore_field_order = true,
                                   bool deep = false) const;
  /// Adds every item of \a other to the field of its name; bad_type for a field
  /// of another type (the items before it stay added, as in Haiku).
  std::expected<void, Error> append(const Message& other);

 private:
  using Item =
      std::variant<bool, std::int8_t, std::uint8_t, std::int16_t, std::uint16_t,
                   std::int32_t, std::uint32_t, std::int64_t, std::uint64_t,
                   float, double, std::string, gfx::Point, gfx::Rect, gfx::Size,
                   gfx::Color, const void*, std::shared_ptr<const Message>,
                   std::vector<std::byte>, layout::Alignment, Messenger>;

  struct Field {
    std::string name;
    TypeCode type{};
    std::vector<Item> items;
  };

  template <typename T>
  std::expected<void, Error> add(std::string_view name, TypeCode type, T value);
  template <typename T>
  std::expected<const T*, Error> find(std::string_view name, TypeCode type,
                                      std::int32_t index) const;
  template <typename T>
  std::expected<void, Error> replace(std::string_view name, TypeCode type,
                                     std::int32_t index, T value);

  Field* find_field(std::string_view name);
  [[nodiscard]] const Field* find_field(std::string_view name) const;

  std::vector<Field> fields_;
  std::unique_ptr<details::MessageDelivery> delivery_;
  std::optional<gfx::Point> drop_point_;
  // set by the window it was dropped on
  gfx::Point drop_offset_ = {0, 0};
  std::int32_t current_specifier_ = -1;
  // the specifier left to resolve, -1 for none
  bool platform_event_ = false;
  bool from_remote_ = false;
  // sent by the platform (Record & Replay),
  // until its looper takes it

  friend class Looper;
  friend class Window;
  friend class Messenger;
  friend class MessageFlattener;
  friend struct details::PlatformEventMark;
  friend struct remote::details::RemoteSourceMark;
};

/// The current specifier of a scripting message, as
/// Message::get_current_specifier() gives it (Haiku: its out parameters).
struct Specifier {
  std::int32_t index;  ///< Its index in the field "specifiers".
  /// The specifier: form as `what`, "property",
  ///  and "index", "range" or "name".
  Message specifier;
  std::uint32_t form;    ///< The specifier's `what`, e.g. index_specifier.
  std::string property;  ///< The property it names.
};

}  // namespace ngui
