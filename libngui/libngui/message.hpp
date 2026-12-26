// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Message: typed, named fields sent between handlers.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>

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

namespace ngui::details {
struct MessageDelivery;
class MessageFlattener;
struct PlatformEventMark;
}  // namespace ngui::details

namespace ngui {
namespace remote::details {
struct RemoteSourceMark;
}

/// A four-character code, as Haiku writes 'LONG': four_char_code("LONG").
/// \param code Four characters and the terminating null, as a string literal.
/// \return The four characters as one number, the first in the highest byte.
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
  /// \param other The field info to compare with.
  /// \return Whether name, type and count are equal.
  bool operator==(const FieldInfo& other) const = default;
};

/// A message: a command `what` and named fields, each a list of
/// items of one type, as Haiku's BMessage. Messages travel between loopers,
/// and, flattened, to the clipboard, through drag and drop and to
/// remote control (specification 20.7).
///
/// Differences to Haiku:
/// - Results are std::expected: not_found for a missing field
///   (B_NAME_NOT_FOUND), out_of_range for a missing index (B_BAD_INDEX),
///   bad_type for an item of another type (B_BAD_TYPE), invalid_argument for
///   an empty name.
/// - Strings are std::string_view in and out. Results that are views
///   (find_string(), find_data(), get_string()) point into the message and
///   stay valid until the message changes or is destroyed; get_string() may
///   instead return the caller's own default, which lives as long as the
///   caller's string does.
/// - Geometry and color are gfx::Point, Rect (half-open), Size and Color.
/// - add_data() takes only types without a typed method of their own; the
///   typed methods are the only way to the built-in types.
/// - flatten() writes a format of NewGUI's own, not Haiku's: versioned,
///   little-endian, canonical (equal messages give equal bytes), with the
///   fields in the order they were added. Pointer and messenger fields
///   cannot be flattened.
/// - A copy of a message carries no delivery: it is not a reply and owes
///   none. To reply later, keep the delivered message itself
///   (Looper::detach_current_message()).
/// - The specifiers of scripting (specification 20.7) are the messages of the
///   field "specifiers"; the current one is not flattened: a message read
///   from flatten() output starts at its last specifier, as a new one does.
class LIBNGUI_EXPORT Message {
 public:
  /// The command, e.g. four_char_code("_QRQ").
  std::uint32_t what = 0;

  /// An empty message with what 0.
  Message();
  /// An empty message with what = \a command.
  /// \param command The message's `what`.
  explicit Message(std::uint32_t command);

  /// A copy of what and the fields, without delivery.
  /// \param other The message to copy.
  Message(const Message& other);
  /// Takes everything, the delivery included.
  /// \param other The message to move from.
  Message(Message&& other) noexcept;
  /// A waiting sender of an unanswered message gets msg_no_reply.
  ~Message();
  /// Copies what and the fields; the delivery is dropped.
  /// \param other The message to copy.
  /// \return This message.
  Message& operator=(const Message& other);
  /// Takes everything, the delivery included.
  /// \param other The message to move from.
  /// \return This message.
  Message& operator=(Message&& other) noexcept;

  /// Same what, same fields in the same order, equal items; floats compare by
  /// their bits, so that NaN equals itself.
  /// \param other The message to compare with.
  /// \return Whether both are equal so.
  bool operator==(const Message& other) const;

  // Drag and drop

  /// It was dropped on a view: dragged in the application
  /// (View::drag_message()) or a file or text from another application.
  /// \return Whether it was dropped on a view.
  [[nodiscard]] bool was_dropped() const;
  /// Where it was dropped, on the screen; (0, 0) if it was not. \a offset gets
  /// the point of the drag's image under the mouse ((0, 0) for drags from other
  /// applications).
  /// \param offset Gets the point of the drag's image under the mouse, (0, 0)
  /// if it was not dropped; nullptr if not wanted.
  /// \return The drop point, in screen coordinates; (0, 0) if it was not
  /// dropped.
  [[nodiscard]] gfx::Point drop_point(gfx::Point* offset = nullptr) const;

  // Delivery and replies

  /// It came through a looper's queue.
  /// \return Whether it came through a looper's queue.
  [[nodiscard]] bool was_delivered() const;
  /// Its sender waits for a reply that is not sent yet.
  /// \return Whether its sender waits for a reply that is not sent yet.
  [[nodiscard]] bool is_source_waiting() const;
  /// It is a reply to another message.
  /// \return Whether it is a reply to another message.
  [[nodiscard]] bool is_reply() const;
  /// For a reply: a copy of the message it answers, as send_reply() was called
  /// on it; nullptr otherwise.
  /// \return The answered message, owned by this one; nullptr if it is no
  /// reply.
  [[nodiscard]] const Message* previous() const;
  /// It came from another process through remote control
  /// (Application::enable_remote_control()), or is a copy of such a message
  /// (Haiku: sent by another team).
  /// \return Whether it came from another process through remote control.
  [[nodiscard]] bool is_source_remote() const;
  /// Its `what` is one of the toolkit's codes, as Haiku tells them: '_' and
  /// three capital letters (msg_quit_requested '_QRQ'). The messages the
  /// toolkit sends itself have such codes too, a view's timers included (a
  /// text view's caret '_TVB', a scroll bar's or a spinner's repetition), so
  /// that a message monitor or a filter can leave them out (NewGUI: a few
  /// had other codes before).
  /// \return Whether its `what` is one of the toolkit's codes.
  [[nodiscard]] bool is_system() const;
  /// Where asynchronous replies go; invalid if nowhere.
  /// \return The messenger replies go to; invalid if nowhere.
  [[nodiscard]] Messenger return_address() const;
  /// Answers the sender, waiting or through its reply messenger. not_found if
  /// there is nobody to answer, invalid_argument if it was answered already
  /// (B_DUPLICATE_REPLY).
  /// \param reply The reply; a copy is sent.
  /// \return Nothing on success; ErrorCode::not_found if there is nobody to
  /// answer or the sender stopped waiting, ErrorCode::invalid_argument if it
  /// was answered already, or the error of sending the reply. A reply that
  /// failed does not count as an answer: it may be sent again.
  [[nodiscard]] std::expected<void, Error> send_reply(const Message& reply);
  /// As above, with an empty reply of \a command.
  /// \param command The reply's `what`.
  /// \return Nothing on success; ErrorCode::not_found if there is nobody to
  /// answer or the sender stopped waiting, ErrorCode::invalid_argument if it
  /// was answered already, or the error of sending the reply. A reply that
  /// failed does not count as an answer: it may be sent again.
  [[nodiscard]] std::expected<void, Error> send_reply(std::uint32_t command);

  // Specifiers (scripting, specification 20.7)

  /// Adds a direct_specifier for \a property and moves the index of the
  /// current specifier on by one, as Haiku's AddSpecifier(): the specifier
  /// added is the current one as long as specifiers are only added (a new
  /// message, or one whose current specifier is the last). After
  /// pop_specifier() or set_current_specifier() it is not, and neither after
  /// remove_name() of the field "specifiers", which leaves the index as it
  /// was; set_current_specifier() chooses the current one then. The same
  /// holds for every add_specifier(). invalid_argument for an empty name.
  /// \param property The property it names; not empty.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a property is
  /// empty, ErrorCode::bad_type if the field "specifiers" holds another type.
  [[nodiscard]] std::expected<void, Error> add_specifier(
      std::string_view property);
  /// Adds an index_specifier: item \a index of \a property.
  /// \param property The property it names; not empty.
  /// \param index The item's index.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a property is
  /// empty, ErrorCode::bad_type if the field "specifiers" holds another type.
  [[nodiscard]] std::expected<void, Error> add_specifier(
      std::string_view property, std::int32_t index);
  /// Adds a range_specifier: \a range items of \a property from \a index on;
  /// invalid_argument for a negative range.
  /// \param property The property it names; not empty.
  /// \param index The index of the first item.
  /// \param range The number of items; not negative.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a range is
  /// negative or \a property empty, ErrorCode::bad_type if the field
  /// "specifiers" holds another type.
  [[nodiscard]] std::expected<void, Error> add_specifier(
      std::string_view property, std::int32_t index, std::int32_t range);
  /// Adds a name_specifier: the item \a name of \a property.
  /// \param property The property it names; not empty.
  /// \param name The item's name.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a property is
  /// empty, ErrorCode::bad_type if the field "specifiers" holds another type.
  [[nodiscard]] std::expected<void, Error> add_specifier(
      std::string_view property, std::string_view name);
  /// Adds \a specifier as it is, e.g. of a form of the application's, and
  /// moves the index of the current specifier on by one: it becomes the
  /// current one under the condition add_specifier(std::string_view) states.
  /// \param specifier The specifier: its form as `what`, "property" and the
  /// form's fields; a copy is added.
  /// \return Nothing on success; ErrorCode::bad_type if the field "specifiers"
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> add_specifier(
      const Message& specifier);
  /// Makes specifier \a index the current one; out_of_range if there is none.
  /// \param index The specifier's index in the field "specifiers", from 0.
  /// \return Nothing on success; ErrorCode::out_of_range if there is no
  /// specifier \a index.
  [[nodiscard]] std::expected<void, Error> set_current_specifier(
      std::int32_t index);
  /// The current specifier, for a handler resolving it. bad_script_syntax if
  /// the message was not delivered, has no current specifier (all popped) or
  /// the specifier names no property.
  /// \return The current specifier; ErrorCode::bad_script_syntax if the message
  /// was not delivered, has no current specifier or the specifier names no
  /// property.
  [[nodiscard]] std::expected<Specifier, Error> get_current_specifier() const;
  /// The index of the current specifier; -1 if there is none (left to resolve).
  /// \return The index of the current specifier in the field "specifiers"; -1
  /// if there is none.
  [[nodiscard]] std::int32_t current_specifier_index() const;
  /// Whether specifiers were added: a scripting message.
  /// \return Whether it has the field "specifiers".
  [[nodiscard]] bool has_specifiers() const;
  /// A handler has resolved the current specifier; the one before becomes
  /// current. bad_script_syntax if the message was not delivered or none is
  /// left, as get_current_specifier() (NewGUI: Haiku gave B_BAD_VALUE).
  /// \return Nothing on success; ErrorCode::bad_script_syntax if the message
  /// was not delivered or no specifier is left.
  [[nodiscard]] std::expected<void, Error> pop_specifier();

  // Fields

  /// The number of fields of \a type.
  /// \param type The type to count; TypeCode::any counts all fields.
  /// \return The number of fields of \a type.
  [[nodiscard]] std::int32_t count_names(TypeCode type = TypeCode::any) const;
  /// No fields.
  /// \return Whether it has no fields.
  [[nodiscard]] bool is_empty() const;
  /// Removes all fields; what stays.
  void make_empty();
  /// The fields of \a type, in the order they were added.
  /// \param type The type of the fields wanted; TypeCode::any for all.
  /// \return The fields of \a type, in the order they were added; empty if
  /// there are none.
  [[nodiscard]] std::vector<FieldInfo> fields(
      TypeCode type = TypeCode::any) const;
  /// The field \a name.
  /// \param name The field's name.
  /// \return What the field holds; ErrorCode::not_found if there is no field
  /// \a name.
  [[nodiscard]] std::expected<FieldInfo, Error> get_info(
      std::string_view name) const;
  /// Whether field \a name has an item \a index of \a type.
  /// \param name The field's name.
  /// \param type The type it must hold; TypeCode::any for every type.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds \a type and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_data(std::string_view name,
                              TypeCode type = TypeCode::any,
                              std::int32_t index = 0) const;
  /// Removes field \a name with all its items.
  /// \param name The field's name.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name.
  [[nodiscard]] std::expected<void, Error> remove_name(std::string_view name);
  /// Removes item \a index; the field goes with its last item.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> remove_data(std::string_view name,
                                                       std::int32_t index = 0);
  /// Renames a field; invalid_argument if \a new_name is empty, already_exists
  /// if another field has it.
  /// \param old_name The field's current name.
  /// \param new_name Its new name; not empty and not taken by another field.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a old_name, ErrorCode::invalid_argument if \a new_name is empty,
  /// ErrorCode::already_exists if it is taken.
  [[nodiscard]] std::expected<void, Error> rename(std::string_view old_name,
                                                  std::string_view new_name);

  // Typed items

  // Bool

  /// Appends a bool to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The bool to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_bool(std::string_view name,
                                                    bool value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<bool, Error> find_bool(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no bool item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] bool get_bool(std::string_view name, bool default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new bool.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_bool(std::string_view name,
                                                        bool value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new bool.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_bool(std::string_view name,
                                                        std::int32_t index,
                                                        bool value);
  /// Whether field \a name holds a bool at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds bools and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_bool(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetBool()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new bool.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_bool(std::string_view name,
                                                    bool value);

  // Int8

  /// Appends an int8 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The int8 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_int8(std::string_view name,
                                                    std::int8_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::int8_t, Error> find_int8(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no int8 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int8_t get_int8(std::string_view name,
                                     std::int8_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new int8.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_int8(std::string_view name,
                                                        std::int8_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new int8.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_int8(std::string_view name,
                                                        std::int32_t index,
                                                        std::int8_t value);
  /// Whether field \a name holds an int8 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds int8s and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_int8(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt8()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new int8.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_int8(std::string_view name,
                                                    std::int8_t value);

  // uint8

  /// Appends a uint8 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The uint8 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_uint8(std::string_view name,
                                                     std::uint8_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::uint8_t, Error> find_uint8(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no uint8 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint8_t get_uint8(std::string_view name,
                                       std::uint8_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new uint8.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_uint8(std::string_view name,
                                                         std::uint8_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new uint8.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_uint8(std::string_view name,
                                                         std::int32_t index,
                                                         std::uint8_t value);
  /// Whether field \a name holds a uint8 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds uint8s and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_uint8(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt8()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new uint8.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_uint8(std::string_view name,
                                                     std::uint8_t value);

  // Int16

  /// Appends an int16 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The int16 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_int16(std::string_view name,
                                                     std::int16_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::int16_t, Error> find_int16(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no int16 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int16_t get_int16(std::string_view name,
                                       std::int16_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new int16.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_int16(std::string_view name,
                                                         std::int16_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new int16.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_int16(std::string_view name,
                                                         std::int32_t index,
                                                         std::int16_t value);
  /// Whether field \a name holds an int16 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds int16s and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_int16(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt16()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new int16.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_int16(std::string_view name,
                                                     std::int16_t value);

  // uint16

  /// Appends a uint16 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The uint16 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_uint16(std::string_view name,
                                                      std::uint16_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::uint16_t, Error> find_uint16(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no uint16 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint16_t get_uint16(std::string_view name,
                                         std::uint16_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new uint16.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_uint16(std::string_view name,
                                                          std::uint16_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new uint16.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_uint16(std::string_view name,
                                                          std::int32_t index,
                                                          std::uint16_t value);
  /// Whether field \a name holds a uint16 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds uint16s and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_uint16(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt16()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new uint16.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_uint16(std::string_view name,
                                                      std::uint16_t value);

  // Int32

  /// Appends an int32 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The int32 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_int32(std::string_view name,
                                                     std::int32_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::int32_t, Error> find_int32(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no int32 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int32_t get_int32(std::string_view name,
                                       std::int32_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new int32.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_int32(std::string_view name,
                                                         std::int32_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new int32.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_int32(std::string_view name,
                                                         std::int32_t index,
                                                         std::int32_t value);
  /// Whether field \a name holds an int32 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds int32s and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_int32(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt32()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new int32.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_int32(std::string_view name,
                                                     std::int32_t value);

  // uint32

  /// Appends a uint32 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The uint32 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_uint32(std::string_view name,
                                                      std::uint32_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::uint32_t, Error> find_uint32(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no uint32 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint32_t get_uint32(std::string_view name,
                                         std::uint32_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new uint32.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_uint32(std::string_view name,
                                                          std::uint32_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new uint32.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_uint32(std::string_view name,
                                                          std::int32_t index,
                                                          std::uint32_t value);
  /// Whether field \a name holds a uint32 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds uint32s and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_uint32(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt32()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new uint32.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_uint32(std::string_view name,
                                                      std::uint32_t value);

  // Int64

  /// Appends an int64 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The int64 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_int64(std::string_view name,
                                                     std::int64_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::int64_t, Error> find_int64(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no int64 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::int64_t get_int64(std::string_view name,
                                       std::int64_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new int64.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_int64(std::string_view name,
                                                         std::int64_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new int64.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_int64(std::string_view name,
                                                         std::int32_t index,
                                                         std::int64_t value);
  /// Whether field \a name holds an int64 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds int64s and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_int64(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetInt64()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new int64.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_int64(std::string_view name,
                                                     std::int64_t value);

  // uint64

  /// Appends a uint64 to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The uint64 to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_uint64(std::string_view name,
                                                      std::uint64_t value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::uint64_t, Error> find_uint64(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no uint64 item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] std::uint64_t get_uint64(std::string_view name,
                                         std::uint64_t default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new uint64.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_uint64(std::string_view name,
                                                          std::uint64_t value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new uint64.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_uint64(std::string_view name,
                                                          std::int32_t index,
                                                          std::uint64_t value);
  /// Whether field \a name holds a uint64 at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds uint64s and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_uint64(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetUInt64()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new uint64.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_uint64(std::string_view name,
                                                      std::uint64_t value);

  // Float

  /// Appends a float to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The float to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_float(std::string_view name,
                                                     float value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<float, Error> find_float(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no float item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] float get_float(std::string_view name,
                                float default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new float.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_float(std::string_view name,
                                                         float value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new float.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_float(std::string_view name,
                                                         std::int32_t index,
                                                         float value);
  /// Whether field \a name holds a float at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds floats and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_float(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetFloat()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new float.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_float(std::string_view name,
                                                     float value);

  // Double

  /// Appends a double to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The double to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_double(std::string_view name,
                                                      double value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<double, Error> find_double(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no double item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] double get_double(std::string_view name,
                                  double default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new double.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_double(std::string_view name,
                                                          double value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new double.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_double(std::string_view name,
                                                          std::int32_t index,
                                                          double value);
  /// Whether field \a name holds a double at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds doubles and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_double(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetDouble()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new double.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_double(std::string_view name,
                                                      double value);

  // String

  /// Appends a string to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The string to append, UTF-8; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_string(std::string_view name,
                                                      std::string_view value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item, a view that stays valid until the message changes;
  /// ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<std::string_view, Error> find_string(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value. The result is a view
  /// with one of two referents, and the caller cannot tell which: copy it to
  /// keep it.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no string item 0. It
  /// is handed back as it is, not copied: a std::string temporary given here
  /// is gone at the end of the full expression, and the result with it.
  /// \return Item 0 of field \a name, a view into the message that stays
  /// valid until the message changes or is destroyed; or \a default_value
  /// itself, a view of the caller's characters, valid as long as they are.
  [[nodiscard]] std::string_view get_string(
      std::string_view name, std::string_view default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new string.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_string(
      std::string_view name, std::string_view value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new string.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_string(
      std::string_view name, std::int32_t index, std::string_view value);
  /// Whether field \a name holds a string at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds strings and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_string(std::string_view name,
                                std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetString()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new string.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_string(std::string_view name,
                                                      std::string_view value);

  // Point

  /// Appends a point to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The point to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_point(std::string_view name,
                                                     const gfx::Point& value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<gfx::Point, Error> find_point(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no point item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Point get_point(std::string_view name,
                                     const gfx::Point& default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new point.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_point(
      std::string_view name, const gfx::Point& value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new point.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_point(
      std::string_view name, std::int32_t index, const gfx::Point& value);
  /// Whether field \a name holds a point at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds points and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_point(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetPoint()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new point.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_point(std::string_view name,
                                                     const gfx::Point& value);

  // Rect

  /// Appends a rectangle to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The rectangle to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_rect(std::string_view name,
                                                    const gfx::Rect& value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<gfx::Rect, Error> find_rect(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no rectangle item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Rect get_rect(std::string_view name,
                                   const gfx::Rect& default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new rectangle.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_rect(std::string_view name,
                                                        const gfx::Rect& value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new rectangle.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_rect(std::string_view name,
                                                        std::int32_t index,
                                                        const gfx::Rect& value);
  /// Whether field \a name holds a rectangle at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds rectangles and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_rect(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetRect()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new rectangle.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_rect(std::string_view name,
                                                    const gfx::Rect& value);

  // Size

  /// Appends a size to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The size to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_size(std::string_view name,
                                                    const gfx::Size& value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<gfx::Size, Error> find_size(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no size item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Size get_size(std::string_view name,
                                   const gfx::Size& default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new size.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_size(std::string_view name,
                                                        const gfx::Size& value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new size.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_size(std::string_view name,
                                                        std::int32_t index,
                                                        const gfx::Size& value);
  /// Whether field \a name holds a size at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds sizes and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_size(std::string_view name,
                              std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetSize()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new size.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_size(std::string_view name,
                                                    const gfx::Size& value);

  // Color

  /// Appends a color to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The color to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_color(std::string_view name,
                                                     const gfx::Color& value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<gfx::Color, Error> find_color(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no color item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] gfx::Color get_color(std::string_view name,
                                     const gfx::Color& default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new color.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_color(
      std::string_view name, const gfx::Color& value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new color.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_color(
      std::string_view name, std::int32_t index, const gfx::Color& value);
  /// Whether field \a name holds a color at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds colors and has an item \a index, false
  /// otherwise.
  [[nodiscard]] bool has_color(std::string_view name,
                               std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetColor()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new color.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_color(std::string_view name,
                                                     const gfx::Color& value);

  // Pointer

  /// Appends a pointer to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The pointer to append; the message does not own what it
  /// points to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_pointer(std::string_view name,
                                                       const void* value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<const void*, Error> find_pointer(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no pointer item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] const void* get_pointer(std::string_view name,
                                        const void* default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new pointer.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_pointer(
      std::string_view name, const void* value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new pointer.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_pointer(
      std::string_view name, std::int32_t index, const void* value);
  /// Whether field \a name holds a pointer at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds pointers and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_pointer(std::string_view name,
                                 std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (Haiku's SetPointer()).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new pointer.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_pointer(std::string_view name,
                                                       const void* value);

  // Alignment

  /// Appends an alignment to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The alignment to append; one outside its enumerators is a
  /// programming error (ADR-138): asserted, else ErrorCode::invalid_argument.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_alignment(
      std::string_view name, const layout::Alignment& value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<layout::Alignment, Error> find_alignment(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no alignment item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] layout::Alignment get_alignment(
      std::string_view name, const layout::Alignment& default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new alignment; as for add_alignment().
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_alignment(
      std::string_view name, const layout::Alignment& value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new alignment; as for add_alignment().
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_alignment(
      std::string_view name, std::int32_t index,
      const layout::Alignment& value);
  /// Whether field \a name holds an alignment at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds alignments and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_alignment(std::string_view name,
                                   std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field.
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new alignment; as for add_alignment().
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_alignment(
      std::string_view name, const layout::Alignment& value);

  // Messenger

  /// Appends a messenger to field \a name; such a field cannot be flattened.
  /// \param name The field's name; not empty.
  /// \param value The messenger to append.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_messenger(
      std::string_view name, const Messenger& value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return The item; ErrorCode::not_found if there is no field \a name,
  /// ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<Messenger, Error> find_messenger(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value.
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no messenger item 0.
  /// \return Item 0 of field \a name, or \a default_value.
  [[nodiscard]] Messenger get_messenger(std::string_view name,
                                        const Messenger& default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new messenger.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_messenger(
      std::string_view name, const Messenger& value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new messenger.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_messenger(
      std::string_view name, std::int32_t index, const Messenger& value);
  /// Whether field \a name holds a messenger at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds messengers and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_messenger(std::string_view name,
                                   std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (NewGUI: as the other types have it).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new messenger.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_messenger(
      std::string_view name, const Messenger& value);

  // Strings (Haiku's BStringList)

  /// Appends each of \a strings to field \a name.
  /// \param name The field's name; not empty.
  /// \param strings The strings to append, UTF-8; the message keeps copies.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type; nothing is
  /// added then.
  [[nodiscard]] std::expected<void, Error> add_strings(
      std::string_view name, std::span<const std::string> strings);
  /// All strings of field \a name.
  /// \param name The field's name.
  /// \return Copies of all its strings; ErrorCode::not_found if there is no
  /// field \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<std::vector<std::string>, Error> find_strings(
      std::string_view name) const;
  /// All strings of field \a name, or \a default_value (NewGUI: as the other
  /// types have get_).
  /// \param name The field's name.
  /// \param default_value Returned if there is no field \a name or it holds
  /// another type.
  /// \return Copies of all its strings, or copies of \a default_value.
  [[nodiscard]] std::vector<std::string> get_strings(
      std::string_view name,
      std::span<const std::string> default_value = {}) const;
  /// Field \a name holds \a strings and nothing else; added if there is no
  /// such field, removed for no strings (NewGUI: as the other types have
  /// set_).
  /// \param name The field's name; not empty if the field is added.
  /// \param strings The strings, UTF-8; the message keeps copies.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type (then it is unchanged).
  [[nodiscard]] std::expected<void, Error> set_strings(
      std::string_view name, std::span<const std::string> strings);

  // Message

  /// Appends a message to field \a name.
  /// \param name The field's name; not empty.
  /// \param value The message to append; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a name is
  /// empty, ErrorCode::bad_type if the field holds another type.
  [[nodiscard]] std::expected<void, Error> add_message(std::string_view name,
                                                       const Message& value);
  /// Item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return A copy of the item; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<Message, Error> find_message(
      std::string_view name, std::int32_t index = 0) const;
  /// Item 0 of field \a name, or \a default_value (NewGUI: as the other
  /// types have it).
  /// \param name The field's name.
  /// \param default_value Returned if field \a name has no message item 0.
  /// \return A copy of item 0 of field \a name, or of \a default_value.
  [[nodiscard]] Message get_message(std::string_view name,
                                    const Message& default_value) const;
  /// Replaces item 0 of field \a name.
  /// \param name The field's name.
  /// \param value The new message; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type.
  [[nodiscard]] std::expected<void, Error> replace_message(
      std::string_view name, const Message& value);
  /// Replaces item \a index of field \a name.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \param value The new message; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::not_found if there is no field
  /// \a name, ErrorCode::bad_type if it holds another type,
  /// ErrorCode::out_of_range if it has no item \a index.
  [[nodiscard]] std::expected<void, Error> replace_message(
      std::string_view name, std::int32_t index, const Message& value);
  /// Whether field \a name holds a message at \a index.
  /// \param name The field's name.
  /// \param index The item's index, from 0.
  /// \return true if field \a name holds messages and has an item \a index,
  /// false otherwise.
  [[nodiscard]] bool has_message(std::string_view name,
                                 std::int32_t index = 0) const;
  /// Replaces item 0 of field \a name, or adds it if there is no such field
  /// (NewGUI: as the other types have it).
  /// \param name The field's name; not empty if the field is added.
  /// \param value The new message; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::invalid_argument if the field is
  /// added and \a name is empty, ErrorCode::bad_type if field \a name
  /// holds another type.
  [[nodiscard]] std::expected<void, Error> set_message(std::string_view name,
                                                       const Message& value);

  // Raw data of an application's own type

  /// Appends bytes of \a type; bad_type for TypeCode::any and the types with
  /// typed methods.
  /// \param name The field's name; not empty.
  /// \param type The type of the bytes: an application's own, not TypeCode::any
  /// and none with typed methods.
  /// \param data The bytes; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::bad_type for TypeCode::any, a type
  /// with typed methods or a field of another type, ErrorCode::invalid_argument
  /// if \a name is empty.
  [[nodiscard]] std::expected<void, Error> add_data(
      std::string_view name, TypeCode type, std::span<const std::byte> data);
  /// The bytes of item \a index; \a type may be TypeCode::any.
  /// \param name The field's name.
  /// \param type The type the field must hold; TypeCode::any for every type.
  /// \param index The item's index, from 0.
  /// \return The bytes, a view that stays valid until the message changes;
  /// ErrorCode::not_found if there is no field \a name, ErrorCode::bad_type if
  /// it holds another type or no raw data, ErrorCode::out_of_range if it has no
  /// item \a index.
  [[nodiscard]] std::expected<std::span<const std::byte>, Error> find_data(
      std::string_view name, TypeCode type, std::int32_t index = 0) const;
  /// Replaces the bytes of item \a index.
  /// \param name The field's name.
  /// \param type The type of the bytes: an application's own, not TypeCode::any
  /// and none with typed methods.
  /// \param index The item's index, from 0.
  /// \param data The new bytes; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::bad_type for TypeCode::any, a type
  /// with typed methods or a field of another type, ErrorCode::not_found if
  /// there is no field \a name, ErrorCode::out_of_range if it has no item
  /// \a index.
  [[nodiscard]] std::expected<void, Error> replace_data(
      std::string_view name, TypeCode type, std::int32_t index,
      std::span<const std::byte> data);
  /// Replaces the bytes of item 0, or adds them if there is no such field
  /// (Haiku's SetData()).
  /// \param name The field's name; not empty if the field is added.
  /// \param type The type of the bytes: an application's own, not TypeCode::any
  /// and none with typed methods.
  /// \param data The new bytes; the message keeps a copy.
  /// \return Nothing on success; ErrorCode::bad_type for TypeCode::any, a type
  /// with typed methods or a field of another type, ErrorCode::invalid_argument
  /// if the field is added and \a name is empty.
  [[nodiscard]] std::expected<void, Error> set_data(
      std::string_view name, TypeCode type, std::span<const std::byte> data);

  // Flattening

  /// The message as bytes; not_supported if it holds pointers or messengers,
  /// also in nested messages. The flattened form counts and measures with 32
  /// bits: out_of_range if a text, a block of data or a nested message is
  /// longer than that, or if there are more fields or items.
  /// \return The flattened bytes; ErrorCode::not_supported if it holds pointers
  /// or messengers, ErrorCode::out_of_range if a length or a count does not
  /// fit into 32 bits (4 GiB in one item).
  [[nodiscard]] std::expected<std::vector<std::byte>, Error> flatten() const;
  /// The size of flatten()'s bytes; its error if it cannot flatten.
  /// \return The size in bytes; the error of flatten() if it cannot flatten.
  [[nodiscard]] std::expected<std::size_t, Error> flattened_size() const;
  /// Replaces this message by the flattened one; bad_data if \a data is not
  /// exactly one, out_of_range beyond 64 levels of nesting. Unchanged on
  /// failure.
  /// \param data The bytes of one flattened message, as flatten() gives them.
  /// \return Nothing on success; ErrorCode::bad_data if \a data is not exactly
  /// one flattened message, ErrorCode::out_of_range beyond 64 levels of
  /// nesting.
  [[nodiscard]] std::expected<void, Error> unflatten(
      std::span<const std::byte> data);
  /// A new message from flatten() output.
  /// \param data The bytes of one flattened message, as flatten() gives them.
  /// \return The message; ErrorCode::bad_data if \a data is not exactly one
  /// flattened message, ErrorCode::out_of_range beyond 64 levels of nesting.
  [[nodiscard]] static std::expected<Message, Error> from_flattened(
      std::span<const std::byte> data);

  /// A readable listing for diagnostics.
  /// \return The `what` and every field with its type and items, one field per
  /// line; strings in double quotes, with a quote, a backslash and control
  /// characters escaped as in C (NewGUI: unescaped before).
  [[nodiscard]] std::string to_string() const;
  /// Writes to_string() to the standard output (Haiku's PrintToStream()).
  void print_to_stream() const;

  // Comparing and joining

  /// Whether both have the same fields with the same items, whatever their
  /// `what`: in any order with \a ignore_field_order; nested messages compared
  /// with has_same_data() too with \a deep, else exactly (operator==).
  /// \param other The message to compare with.
  /// \param ignore_field_order true to accept the fields in any order.
  /// \param deep true to compare nested messages with has_same_data() too.
  /// \return Whether both have the same fields with the same items.
  [[nodiscard]] bool has_same_data(const Message& other,
                                   bool ignore_field_order = true,
                                   bool deep = false) const;
  /// Adds every item of \a other to the field of its name; bad_type for a field
  /// of another type, and the message is then unchanged (NewGUI: Haiku keeps
  /// the items of the fields before it).
  /// \param other The message whose items are added; may be this message.
  /// \return Nothing on success; ErrorCode::bad_type for a field of another
  /// type, with nothing added.
  [[nodiscard]] std::expected<void, Error> append(const Message& other);

 private:
  using Item =
      std::variant<bool, std::int8_t, std::uint8_t, std::int16_t, std::uint16_t,
                   std::int32_t, std::uint32_t, std::int64_t, std::uint64_t,
                   float, double, std::string, gfx::Point, gfx::Rect, gfx::Size,
                   gfx::Color, const void*, std::shared_ptr<const Message>,
                   std::vector<std::byte>, layout::Alignment, Messenger>;

  struct Field {
    std::string name;
    // add() sets it; there is no type code for "none".
    // NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization)
    TypeCode type{};
    // Invariant: never empty, a field exists only while it has an item.
    // FieldInfo::count ("at least 1") and the item-0 forms of replace_*() and
    // set_*(), which report no out_of_range, rely on it. Four places keep it:
    // add() makes a field only together with its first item, remove_data()
    // erases the field with its last item, set_strings() erases it for an empty
    // list, and unflatten() refuses a field with a count of 0. A new mutator or
    // reader has to keep it as well.
    std::vector<Item> items;
  };

  template <typename T>
  [[nodiscard]] std::expected<void, Error> add(std::string_view name,
                                               TypeCode type, T value);
  template <typename T>
  [[nodiscard]] std::expected<const T*, Error> find(std::string_view name,
                                                    TypeCode type,
                                                    std::int32_t index) const;
  template <typename T>
  [[nodiscard]] std::expected<void, Error> replace(std::string_view name,
                                                   TypeCode type,
                                                   std::int32_t index, T value);

  Field* find_field(std::string_view name);
  [[nodiscard]] const Field* find_field(std::string_view name) const;

  std::vector<Field> fields_;
  std::unique_ptr<details::MessageDelivery> delivery_;
  // where it was dropped, set by the window it was dropped on (drop_point())
  std::optional<gfx::Point> drop_point_;
  // the point of the drag's image under the mouse (drop_point()'s offset)
  gfx::Point drop_offset_ = {0, 0};
  // the specifier left to resolve, -1 for none
  std::int32_t current_specifier_ = -1;
  // sent by the platform (Record & Replay), until its looper takes it
  bool platform_event_ = false;
  // a mouse move of the window system, which its looper may drop when a newer
  // one follows it
  bool may_drop_ = false;
  // came from another process through remote control (is_source_remote())
  bool from_remote_ = false;

  friend class Looper;
  friend class Window;
  friend class Messenger;
  friend class details::MessageFlattener;
  friend struct details::PlatformEventMark;
  friend struct remote::details::RemoteSourceMark;
};

/// The current specifier of a scripting message, as
/// Message::get_current_specifier() gives it (Haiku: its out parameters).
struct Specifier {
  std::int32_t index;  ///< Its index in the field "specifiers".
  /// The specifier: form as `what`, "property", and "index", "range" or "name".
  Message specifier;
  std::uint32_t form;    ///< The specifier's `what`, e.g. index_specifier.
  std::string property;  ///< The property it names.
};

}  // namespace ngui
