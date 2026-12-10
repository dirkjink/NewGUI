/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/message.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>

#include "support/address_space_limit.hpp"

namespace {

using namespace ngui;

constexpr std::uint32_t kWhat = FourCharCode("TEST");

// A message with one field of every flattenable type, the integers at
// their limits, and a nested message.
BMessage EveryType() {
  BMessage nested(FourCharCode("NEST"));
  (void)nested.AddString("inner", "ä");

  BMessage message(kWhat);
  (void)message.AddBool("bool", true);
  (void)message.AddInt8("int8", std::numeric_limits<std::int8_t>::min());
  (void)message.AddUInt8("uint8", 255);
  (void)message.AddInt16("int16", -32768);
  (void)message.AddUInt16("uint16", 65535);
  (void)message.AddInt32("int32", std::numeric_limits<std::int32_t>::min());
  (void)message.AddUInt32("uint32", 0xdeadbeef);
  (void)message.AddInt64("int64", std::numeric_limits<std::int64_t>::min());
  (void)message.AddUInt64("uint64", std::numeric_limits<std::uint64_t>::max());
  (void)message.AddFloat("float", -0.0f);
  (void)message.AddDouble("double", std::numeric_limits<double>::quiet_NaN());
  (void)message.AddString("string", "Grüße\n");
  (void)message.AddPoint("point", {1.5f, -2});
  (void)message.AddRect("rect", {0, 0, 10, 20});
  (void)message.AddSize("size", {3, 4});
  (void)message.AddColor("color", {0.25f, 0.5f, 0.75f, 1});
  (void)message.AddMessage("message", nested);
  const std::array<std::byte, 3> raw = {std::byte{1}, std::byte{0},
                                        std::byte{255}};
  (void)message.AddData("raw", static_cast<BTypeCode>(FourCharCode("MyTy")),
                        raw);
  return message;
}

TEST(MessageTest, TypedFieldsKeepTheirItems) {
  // What is tested: The Add, Find, Get, Replace and Has methods of several
  // types, with several items in one field.
  // Success criteria: Items come back in the order they were added and
  // with their exact values; Get gives the item or the default; Replace
  // changes one item; Has tells whether an item of that type exists.
  // Why it matters: BMessage is how every part of the toolkit talks
  // (module G2); ported code uses exactly these method families.
  //
  // Given
  BMessage message(kWhat);

  // When
  ASSERT_TRUE(message.AddInt32("value", 1).has_value());
  ASSERT_TRUE(message.AddInt32("value", 2).has_value());
  ASSERT_TRUE(message.AddString("label", "OK").has_value());
  ASSERT_TRUE(message.AddRect("frame", {1, 2, 30, 40}).has_value());
  ASSERT_TRUE(message.ReplaceInt32("value", 1, 3).has_value());
  ASSERT_TRUE(message.AddPointer("target", &message).has_value());

  // Then
  EXPECT_EQ(message.what, kWhat);
  EXPECT_EQ(*message.FindInt32("value"), 1);
  EXPECT_EQ(*message.FindInt32("value", 1), 3);
  EXPECT_EQ(*message.FindString("label"), "OK");
  EXPECT_EQ(*message.FindRect("frame"), (gfx::Rect{1, 2, 30, 40}));
  EXPECT_EQ(*message.FindPointer("target"), &message);
  EXPECT_EQ(message.GetInt32("value", 7), 1);
  EXPECT_EQ(message.GetInt32("missing", 7), 7);
  EXPECT_EQ(message.GetString("value", "fallback"), "fallback");
  EXPECT_TRUE(message.HasInt32("value", 1));
  EXPECT_FALSE(message.HasInt32("value", 2));
  EXPECT_FALSE(message.HasString("value"));
  EXPECT_TRUE(message.HasData("value"));
  EXPECT_TRUE(message.HasData("value", BTypeCode::Int32, 1));
  EXPECT_FALSE(message.HasData("value", BTypeCode::String));
}

TEST(MessageTest, ErrorsMatchHaikusStatusCodes) {
  // What is tested: Find, Add and Replace with a missing field, a missing
  // index, another type and an empty name.
  // Success criteria: NotFound (B_NAME_NOT_FOUND), OutOfRange
  // (B_BAD_INDEX), BadType (B_BAD_TYPE) and InvalidArgument; a failed Add
  // changes nothing.
  // Why it matters: Haiku code distinguishes these cases, e.g. a missing
  // optional field from a wrong one; the codes map them one to one.
  //
  // Given
  BMessage message;
  (void)message.AddInt32("value", 1);

  // When / Then
  EXPECT_EQ(message.FindInt32("missing").error().code, ErrorCode::NotFound);
  EXPECT_EQ(message.FindInt32("value", 1).error().code, ErrorCode::OutOfRange);
  EXPECT_EQ(message.FindInt32("value", -1).error().code, ErrorCode::OutOfRange);
  EXPECT_EQ(message.FindString("value").error().code, ErrorCode::BadType);
  EXPECT_EQ(message.AddString("value", "x").error().code, ErrorCode::BadType);
  EXPECT_EQ(message.AddInt32("", 1).error().code, ErrorCode::InvalidArgument);
  EXPECT_EQ(message.ReplaceInt32("missing", 1).error().code,
            ErrorCode::NotFound);
  EXPECT_EQ(message.ReplaceInt32("value", 1, 5).error().code,
            ErrorCode::OutOfRange);
  EXPECT_EQ(message.ReplaceFloat("value", 1.0f).error().code,
            ErrorCode::BadType);
  EXPECT_EQ(message.GetInfo("value")->count, 1);
}

TEST(MessageTest, FieldsCanBeListedRenamedAndRemoved) {
  // What is tested: CountNames(), Fields(), GetInfo(), Rename(),
  // RemoveData(), RemoveName(), MakeEmpty() and IsEmpty().
  // Success criteria: Fields are listed in the order they were added,
  // filtered by type; a rename keeps the position and refuses an empty or
  // taken name; removing the last item removes the field; MakeEmpty()
  // keeps what.
  // Why it matters: Generic code (scripting, the test driver, diagnostics)
  // walks the fields of a message it does not know.
  //
  // Given
  BMessage message(kWhat);
  (void)message.AddInt32("a", 1);
  (void)message.AddString("b", "x");
  (void)message.AddInt32("c", 2);
  (void)message.AddInt32("c", 3);

  // When / Then
  EXPECT_EQ(message.CountNames(), 3);
  EXPECT_EQ(message.CountNames(BTypeCode::Int32), 2);
  EXPECT_EQ(message.Fields(BTypeCode::Int32),
            (std::vector<BFieldInfo>{{"a", BTypeCode::Int32, 1},
                                     {"c", BTypeCode::Int32, 2}}));
  EXPECT_EQ(*message.GetInfo("b"), (BFieldInfo{"b", BTypeCode::String, 1}));
  EXPECT_EQ(message.GetInfo("z").error().code, ErrorCode::NotFound);

  EXPECT_TRUE(message.Rename("a", "first").has_value());
  EXPECT_EQ(message.Rename("first", "b").error().code,
            ErrorCode::InvalidArgument);
  EXPECT_EQ(message.Rename("first", "").error().code,
            ErrorCode::InvalidArgument);
  EXPECT_EQ(message.Fields().front().name, "first");

  EXPECT_TRUE(message.RemoveData("c", 0).has_value());
  EXPECT_EQ(*message.FindInt32("c"), 3);
  EXPECT_TRUE(message.RemoveData("c").has_value());
  EXPECT_FALSE(message.HasData("c"));
  EXPECT_EQ(message.RemoveData("c").error().code, ErrorCode::NotFound);
  EXPECT_TRUE(message.RemoveName("b").has_value());
  EXPECT_EQ(message.CountNames(), 1);

  message.MakeEmpty();
  EXPECT_TRUE(message.IsEmpty());
  EXPECT_EQ(message.what, kWhat);
}

TEST(MessageTest, NestedMessagesAndRawDataAreValues) {
  // What is tested: AddMessage() followed by a change of the original;
  // copying a message; AddData(), FindData() and ReplaceData() with an
  // application's own type, and with a type that has typed methods.
  // Success criteria: A nested message and a copy are independent values;
  // raw bytes come back exactly; AddData() refuses Int32 and Any with
  // BadType, FindData() on an Int32 field gives BadType.
  // Why it matters: Messages are values that travel between threads; a
  // shared nested message changed by its sender would be a data race.
  //
  // Given
  BMessage inner(FourCharCode("INNR"));
  (void)inner.AddInt32("x", 1);
  BMessage outer;
  (void)outer.AddMessage("inner", inner);
  const auto ownType = static_cast<BTypeCode>(FourCharCode("MyTy"));
  const std::array<std::byte, 2> bytes = {std::byte{7}, std::byte{8}};
  const std::array<std::byte, 1> other = {std::byte{9}};

  // When
  (void)inner.ReplaceInt32("x", 2);
  BMessage copy = outer;
  (void)copy.AddInt32("extra", 1);
  (void)outer.AddData("raw", ownType, bytes);
  (void)outer.AddInt32("number", 1);

  // Then
  EXPECT_EQ(*outer.FindMessage("inner")->FindInt32("x"), 1);
  EXPECT_EQ(outer.FindMessage("inner")->what, FourCharCode("INNR"));
  EXPECT_FALSE(outer.HasData("extra"));
  const auto found = outer.FindData("raw", ownType);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(std::vector<std::byte>(found->begin(), found->end()),
            std::vector<std::byte>(bytes.begin(), bytes.end()));
  EXPECT_TRUE(outer.ReplaceData("raw", ownType, 0, other).has_value());
  EXPECT_EQ(outer.FindData("raw", BTypeCode::Any)->size(), 1u);
  EXPECT_EQ(outer.AddData("n", BTypeCode::Int32, bytes).error().code,
            ErrorCode::BadType);
  EXPECT_EQ(outer.AddData("n", BTypeCode::Any, bytes).error().code,
            ErrorCode::BadType);
  EXPECT_EQ(outer.FindData("number", BTypeCode::Any).error().code,
            ErrorCode::BadType);
}

TEST(MessageTest, FlatteningIsCanonical) {
  // What is tested: Flatten() and FromFlattened() of a message with every
  // flattenable type, -0.0, NaN, the integer limits, UTF-8 strings and a
  // nested message; the exact bytes of a small message; pointers.
  // Success criteria: The round trip gives an equal message and flattening
  // it again gives the same bytes; the small message has exactly the
  // documented layout; a pointer field, also nested, gives NotSupported.
  // Why it matters: Flattened messages go to the clipboard, through drag
  // and drop and to remote control (specification 20.7); a canonical form
  // makes them comparable and testable.
  //
  // Given
  const BMessage message = EveryType();
  BMessage small(FourCharCode("abcd"));
  (void)small.AddBool("b", true);
  BMessage withPointer;
  (void)withPointer.AddPointer("p", &small);
  BMessage nestedPointer;
  (void)nestedPointer.AddMessage("m", withPointer);

  // When
  const auto bytes = message.Flatten();
  ASSERT_TRUE(bytes.has_value());
  const auto restored = BMessage::FromFlattened(*bytes);

  // Then
  ASSERT_TRUE(restored.has_value()) << restored.error().message;
  EXPECT_EQ(*restored, message);
  EXPECT_EQ(*restored->Flatten(), *bytes);
  EXPECT_TRUE(std::isnan(*restored->FindDouble("double")));
  EXPECT_TRUE(std::signbit(*restored->FindFloat("float")));
  EXPECT_EQ(*restored->FindString("string"), "Grüße\n");

  const std::vector<std::uint8_t> expected = {
      'N', 'G', 'M', 'S', 1,    // magic, version
      'd', 'c', 'b', 'a',       // what, little-endian
      1,   0,   0,   0,         // one field
      1,   0,   0,   0,   'b',  // name
      'L', 'O', 'O', 'B',       // type 'BOOL', little-endian
      1,   0,   0,   0,         // one item
      1};                       // true
  const auto smallBytes = *small.Flatten();
  std::vector<std::uint8_t> actual;
  actual.reserve(smallBytes.size());
  for (const std::byte byte : smallBytes) {
    actual.push_back(static_cast<std::uint8_t>(byte));
  }
  EXPECT_EQ(actual, expected);

  EXPECT_EQ(withPointer.Flatten().error().code, ErrorCode::NotSupported);
  EXPECT_EQ(nestedPointer.Flatten().error().code, ErrorCode::NotSupported);
}

TEST(MessageTest, DamagedFlattenedDataIsRefused) {
  // What is tested: Unflatten() of every proper prefix of a flattened
  // message, of the message with a trailing byte, a wrong magic, a wrong
  // version, a bool of 2, a repeated field name, a field count that the
  // data cannot hold, and 65 nested levels.
  // Success criteria: BadData for all of them, OutOfRange for the
  // nesting; the message being unflattened into is unchanged.
  // Why it matters: Flattened messages come from other processes; damaged
  // or forged data must neither crash nor allocate without bound.
  //
  // Given
  const std::vector<std::byte> good = *EveryType().Flatten();
  BMessage target(FourCharCode("KEEP"));
  (void)target.AddInt32("kept", 1);
  const BMessage before = target;
  const auto refused = [&](std::vector<std::byte> data) {
    const auto result = target.Unflatten(data);
    return result.has_value() ? ErrorCode{} : result.error().code;
  };
  const auto changed = [&](std::size_t offset, std::uint8_t value) {
    std::vector<std::byte> data = good;
    data[offset] = static_cast<std::byte>(value);
    return data;
  };

  // When / Then
  for (std::size_t length = 0; length < good.size(); length++) {
    const std::vector<std::byte> prefix(
        good.begin(), good.begin() + static_cast<std::ptrdiff_t>(length));
    ASSERT_EQ(refused(prefix), ErrorCode::BadData) << "length " << length;
  }
  std::vector<std::byte> trailing = good;
  trailing.push_back(std::byte{0});
  EXPECT_EQ(refused(trailing), ErrorCode::BadData);
  EXPECT_EQ(refused(changed(0, 'X')), ErrorCode::BadData);
  EXPECT_EQ(refused(changed(4, 2)), ErrorCode::BadData);
  // The first field is "bool": name length at 13, name at 17, type at 21,
  // count at 25, the item at 29.
  EXPECT_EQ(refused(changed(29, 2)), ErrorCode::BadData);
  EXPECT_EQ(refused(changed(9, 0xff)), ErrorCode::BadData);

  BMessage twice;
  (void)twice.AddInt32("a", 1);
  (void)twice.AddInt32("b", 2);
  std::vector<std::byte> repeated = *twice.Flatten();
  // The second field starts at 13 + (4 + 1 + 4 + 4 + 4) = 30, its name
  // after the length at 34.
  ASSERT_EQ(repeated[34], std::byte{'b'});
  repeated[34] = std::byte{'a'};
  EXPECT_EQ(refused(repeated), ErrorCode::BadData);
  EXPECT_NE(BMessage::FromFlattened(repeated).error().message.find("repeated"),
            std::string::npos);

  BMessage deep;
  for (int level = 0; level < 65; level++) {
    BMessage outer;
    (void)outer.AddMessage("m", deep);
    deep = outer;
  }
  EXPECT_EQ(refused(*deep.Flatten()), ErrorCode::OutOfRange);
  EXPECT_EQ(target, before);
}

TEST(MessageTest, ToStringListsTheFields) {
  // What is tested: ToString() of a message with an int32, a string and a
  // nested message.
  // Success criteria: what and the types as four-character codes, every
  // item, the nested message indented.
  // Why it matters: The test driver prints pending messages when a test
  // does not become idle (specification 20.4, T3).
  //
  // Given
  BMessage nested(FourCharCode("NEST"));
  (void)nested.AddBool("on", true);
  BMessage message(FourCharCode("ABCD"));
  (void)message.AddInt32("n", -1);
  (void)message.AddInt32("n", 2);
  (void)message.AddString("s", "x");
  (void)message.AddMessage("m", nested);

  // When / Then
  EXPECT_EQ(message.ToString(),
            "BMessage('ABCD') {\n"
            "  n 'LONG': -1 2\n"
            "  s 'CSTR': \"x\"\n"
            "  m 'MSGG': BMessage('NEST') {\n"
            "    on 'BOOL': true\n"
            "  }\n"
            "}\n");
}

// Every method of one type family on a field "f" with two items, \a first
// and \a second, next to a field "raw" of raw data.
#define CHECK_FAMILY(Name, first, second)                                      \
  do {                                                                         \
    SCOPED_TRACE(#Name);                                                       \
    BMessage message(kWhat);                                                   \
    EXPECT_TRUE(message.Add##Name("f", first).has_value());                    \
    EXPECT_TRUE(message.Add##Name("f", second).has_value());                   \
    EXPECT_TRUE(message.Find##Name("f", 1) == (second));                       \
    EXPECT_TRUE(message.Replace##Name("f", 1, first).has_value());             \
    EXPECT_TRUE(message.Replace##Name("f", second).has_value());               \
    EXPECT_TRUE(message.Find##Name("f") == (second));                          \
    EXPECT_TRUE(message.Find##Name("f", 1) == (first));                        \
    EXPECT_TRUE(message.Has##Name("f", 1));                                    \
    EXPECT_FALSE(message.Has##Name("f", 2));                                   \
    EXPECT_EQ(message.Find##Name("f", 2).error().code, ErrorCode::OutOfRange); \
    EXPECT_EQ(message.Find##Name("missing").error().code,                      \
              ErrorCode::NotFound);                                            \
    EXPECT_EQ(message.Replace##Name("missing", first).error().code,            \
              ErrorCode::NotFound);                                            \
    EXPECT_EQ(message.Replace##Name("f", 5, first).error().code,               \
              ErrorCode::OutOfRange);                                          \
    (void)message.AddData("raw", BTypeCode::Raw, kRawBytes);                   \
    EXPECT_EQ(message.Find##Name("raw").error().code, ErrorCode::BadType);     \
    EXPECT_FALSE(message.Has##Name("raw"));                                    \
    EXPECT_EQ(message.Add##Name("raw", first).error().code,                    \
              ErrorCode::BadType);                                             \
    EXPECT_EQ(message.Replace##Name("raw", first).error().code,                \
              ErrorCode::BadType);                                             \
    BMessage copy = message;                                                   \
    EXPECT_TRUE(copy == message);                                              \
    (void)copy.Replace##Name("f", first);                                      \
    EXPECT_FALSE(copy == message);                                             \
  } while (false)

// Get##Name with a missing field and with an item.
#define CHECK_GET(Name, value, fallback)                               \
  do {                                                                 \
    SCOPED_TRACE(#Name);                                               \
    BMessage message;                                                  \
    (void)message.Add##Name("f", value);                               \
    EXPECT_TRUE(message.Get##Name("f", fallback) == (value));          \
    EXPECT_TRUE(message.Get##Name("missing", fallback) == (fallback)); \
  } while (false)

constexpr std::array<std::byte, 3> kRawBytes = {std::byte{1}, std::byte{2},
                                                std::byte{3}};

TEST(MessageTest, EveryTypeHasTheWholeFamily) {
  // What is tested: For each of the 18 types (bool to nested message):
  // Add twice, Find, Replace by index and the first, Has, Get with and
  // without the field; Find, Replace and Has out of range, of a missing
  // field and of a field of raw data; a copy and a changed copy.
  // Success criteria: The items come back as added and replaced; a
  // missing index is OutOfRange, a missing field NotFound, another type
  // BadType (also for Add to it); a copy is equal, a changed copy is not.
  // Why it matters: The methods of each type are generated by one macro;
  // each type's instance is its own code that ported code calls (the
  // coverage showed most of them untested).
  //
  // Given
  BMessage nestedA(FourCharCode("NSTA"));
  (void)nestedA.AddInt32("n", 1);
  BMessage nestedB(FourCharCode("NSTB"));
  int pointee = 0;

  // When / Then
  CHECK_FAMILY(Bool, true, false);
  CHECK_FAMILY(Int8, std::int8_t{-8}, std::int8_t{8});
  CHECK_FAMILY(UInt8, std::uint8_t{8}, std::uint8_t{250});
  CHECK_FAMILY(Int16, std::int16_t{-16}, std::int16_t{16});
  CHECK_FAMILY(UInt16, std::uint16_t{16}, std::uint16_t{65000});
  CHECK_FAMILY(Int32, -32, 32);
  CHECK_FAMILY(UInt32, 32u, 4000000000u);
  CHECK_FAMILY(Int64, std::int64_t{-64}, std::int64_t{1} << 40);
  CHECK_FAMILY(UInt64, std::uint64_t{64}, std::uint64_t{1} << 63);
  CHECK_FAMILY(Float, 0.5f, -1.25f);
  CHECK_FAMILY(Double, 0.25, -2.5);
  CHECK_FAMILY(Pointer, static_cast<const void*>(&pointee),
               static_cast<const void*>(&nestedA));
  CHECK_FAMILY(String, "one", "two");
  CHECK_FAMILY(Point, (gfx::Point{1, 2}), (gfx::Point{3, 4}));
  CHECK_FAMILY(Rect, (gfx::Rect{1, 2, 3, 4}), (gfx::Rect{5, 6, 7, 8}));
  CHECK_FAMILY(Size, (gfx::Size{1, 2}), (gfx::Size{3, 4}));
  CHECK_FAMILY(Color, (gfx::Color{1, 0, 0, 1}), (gfx::Color{0, 0, 1, 0.5f}));
  CHECK_FAMILY(Message, nestedA, nestedB);

  CHECK_GET(Bool, true, false);
  CHECK_GET(Int8, std::int8_t{-8}, std::int8_t{0});
  CHECK_GET(UInt8, std::uint8_t{8}, std::uint8_t{0});
  CHECK_GET(Int16, std::int16_t{-16}, std::int16_t{0});
  CHECK_GET(UInt16, std::uint16_t{16}, std::uint16_t{0});
  CHECK_GET(UInt32, 32u, 0u);
  CHECK_GET(Int64, std::int64_t{-64}, std::int64_t{0});
  CHECK_GET(UInt64, std::uint64_t{64}, std::uint64_t{0});
  CHECK_GET(Float, 0.5f, 0.0f);
  CHECK_GET(Double, 0.25, 0.0);
  CHECK_GET(Pointer, static_cast<const void*>(&pointee),
            static_cast<const void*>(nullptr));
  CHECK_GET(Size, (gfx::Size{1, 2}), (gfx::Size{0, 0}));
  CHECK_GET(Color, (gfx::Color{1, 0, 0, 1}), (gfx::Color{0, 0, 0, 0}));
}

#undef CHECK_GET
#undef CHECK_FAMILY

TEST(MessageTest, RawDataAndDamagedInputAreChecked) {
  // What is tested: ReplaceData() of raw data, with a typed type and with
  // Any; Unflatten() of damaged data into a message with a field;
  // RemoveName() and RemoveData() of what is not there; Rename() to the
  // same name.
  // Success criteria: Raw data is replaced; typed types and Any are
  // BadType, as for AddData(). Damaged data is refused and leaves the
  // message as it was. A missing field is NotFound, a missing item
  // OutOfRange; renaming a field to its own name is fine.
  // Why it matters: Messages come from other code and, flattened, from
  // outside; every way in has to refuse what does not fit.
  //
  // Given
  BMessage message(kWhat);
  (void)message.AddData("raw", BTypeCode::Raw, kRawBytes);
  const std::array<std::byte, 1> other = {std::byte{9}};
  const std::array<std::byte, 4> damaged = {std::byte{'N'}, std::byte{'G'},
                                            std::byte{'M'}, std::byte{'S'}};

  // When / Then
  EXPECT_TRUE(message.ReplaceData("raw", BTypeCode::Raw, 0, other).has_value());
  EXPECT_EQ(message.FindData("raw", BTypeCode::Raw)->size(), 1u);
  EXPECT_EQ(message.ReplaceData("raw", BTypeCode::Int32, 0, other).error().code,
            ErrorCode::BadType);
  EXPECT_EQ(message.ReplaceData("raw", BTypeCode::Any, 0, other).error().code,
            ErrorCode::BadType);
  EXPECT_FALSE(message.Unflatten(damaged).has_value());
  EXPECT_TRUE(message.HasData("raw"));
  EXPECT_EQ(message.what, kWhat);
  EXPECT_EQ(message.RemoveName("missing").error().code, ErrorCode::NotFound);
  EXPECT_EQ(message.RemoveData("raw", 3).error().code, ErrorCode::OutOfRange);
  EXPECT_TRUE(message.Rename("raw", "raw").has_value());
}

TEST(MessageTest, ToStringShowsEveryType) {
  // What is tested: ToString() of a message with a negative and an
  // unsigned integer, a float, a point, a rect, a size, a color, raw data
  // and a bool, and what with a byte that cannot be printed.
  // Success criteria: Each item in its form (sizes as "WxH", raw data as
  // its length in bytes), and a '?' for the byte in what.
  // Why it matters: The test driver prints pending messages when a test
  // hangs (specification 20.4, T3); every type must be readable there.
  //
  // Given
  BMessage message(0x41420143);  // 'AB', 0x01, 'C'
  (void)message.AddInt8("i", -3);
  (void)message.AddUInt64("u", 7);
  (void)message.AddFloat("f", 0.5f);
  (void)message.AddPoint("p", {1, 2});
  (void)message.AddRect("r", {1, 2, 3, 4});
  (void)message.AddSize("s", {5, 6});
  (void)message.AddColor("c", {1, 0, 0, 1});
  (void)message.AddData("d", BTypeCode::Raw, kRawBytes);
  (void)message.AddBool("b", false);

  // When
  const std::string text = message.ToString();

  // Then
  EXPECT_NE(text.find("BMessage('AB?C')"), std::string::npos);
  EXPECT_NE(text.find(" -3"), std::string::npos);
  EXPECT_NE(text.find(" 7"), std::string::npos);
  EXPECT_NE(text.find(" 0.5"), std::string::npos);
  EXPECT_NE(text.find(" (1 2)"), std::string::npos);
  EXPECT_NE(text.find(" [1 2 3 4]"), std::string::npos);
  EXPECT_NE(text.find(" 5x6"), std::string::npos);
  EXPECT_NE(text.find(" (1 0 0 1)"), std::string::npos);
  EXPECT_NE(text.find(" 3 bytes"), std::string::npos);
  EXPECT_NE(text.find(" false"), std::string::npos);
}

TEST(MessageTest, SetReplacesTheFirstItemOrAdds) {
  // What is tested: SetInt32() on a message without the field, then twice
  // on it after a second item was added; SetString(), SetPoint(),
  // SetAlignment() and SetData() (an own type) the same way; SetInt32() on
  // a field of strings.
  // Success criteria: The first Set adds the field; later ones replace
  // item 0 and leave the others (Haiku's SetData(): ReplaceData(), else
  // AddData()); a field of another type is BadType and stays.
  // Why it matters: Ported code sets fields without asking first whether
  // they exist.
  //
  // Given
  BMessage message(kWhat);
  const std::array<std::byte, 2> first = {std::byte{1}, std::byte{2}};
  const std::array<std::byte, 1> second = {std::byte{9}};
  const auto own = static_cast<BTypeCode>(FourCharCode("MyTy"));

  // When
  ASSERT_TRUE(message.SetInt32("count", 1).has_value());
  (void)message.AddInt32("count", 2);
  ASSERT_TRUE(message.SetInt32("count", 3).has_value());
  ASSERT_TRUE(message.SetString("name", "a").has_value());
  ASSERT_TRUE(message.SetString("name", "b").has_value());
  ASSERT_TRUE(message.SetPoint("where", {1, 2}).has_value());
  ASSERT_TRUE(message
                  .SetAlignment("align", {BHorizontalAlignment::Left,
                                          BVerticalAlignment::Top})
                  .has_value());
  ASSERT_TRUE(message
                  .SetAlignment("align", {BHorizontalAlignment::Right,
                                          BVerticalAlignment::Bottom})
                  .has_value());
  ASSERT_TRUE(message.SetData("raw", own, first).has_value());
  ASSERT_TRUE(message.SetData("raw", own, second).has_value());
  const auto wrong = message.SetInt32("name", 5);

  // Then
  EXPECT_EQ(message.FindInt32("count", 0).value_or(-1), 3);
  EXPECT_EQ(message.FindInt32("count", 1).value_or(-1), 2);
  EXPECT_EQ(message.GetString("name", ""), "b");
  EXPECT_EQ(message.GetPoint("where", {}), (gfx::Point{1, 2}));
  EXPECT_EQ(
      message.GetAlignment("align", {}),
      (BAlignment{BHorizontalAlignment::Right, BVerticalAlignment::Bottom}));
  ASSERT_TRUE(message.FindData("raw", own).has_value());
  EXPECT_EQ(message.FindData("raw", own)->size(), 1u);
  ASSERT_FALSE(wrong.has_value());
  EXPECT_EQ(wrong.error().code, ErrorCode::BadType);
  EXPECT_EQ(message.GetString("name", ""), "b");
}

TEST(MessageTest, AlignmentsFlattenMessengersDoNot) {
  // What is tested: An alignment field (two items) flattened and read
  // back; its bytes with a horizontal part of 9; a messenger field: Add,
  // Find, Get, Replace, Has, Flatten(); bytes that name a messenger field.
  // Success criteria: The alignments come back equal; 9 is no
  // BHorizontalAlignment, BadData; a messenger is found as added, its
  // field cannot be flattened (NotSupported, as pointers), and data that
  // claims one is BadData.
  // Why it matters: Haiku's messages carry alignments (B_ALIGNMENT_TYPE)
  // and messengers (B_MESSENGER_TYPE) for replies to other handlers;
  // messengers point into this process and must not travel.
  //
  // Given
  BMessage message(kWhat);
  (void)message.AddAlignment(
      "align", {BHorizontalAlignment::Center, BVerticalAlignment::Middle});
  (void)message.AddAlignment(
      "align", {BHorizontalAlignment::UseFullWidth, BVerticalAlignment::Unset});
  BMessage withMessenger(kWhat);
  const BMessenger none;

  // When
  const std::vector<std::byte> bytes = *message.Flatten();
  const auto back = BMessage::FromFlattened(bytes);
  std::vector<std::byte> bad = bytes;
  // the first item behind the header (13: "NGMS", version, what, field
  // count), the name (4 + 5), type and count (8)
  bad[13 + 4 + 5 + 8] = std::byte{9};
  const auto refused = BMessage::FromFlattened(bad);
  ASSERT_TRUE(withMessenger.AddMessenger("reply", none).has_value());
  const bool has = withMessenger.HasMessenger("reply");
  const BMessenger found = withMessenger.GetMessenger("reply", BMessenger());
  ASSERT_TRUE(withMessenger.ReplaceMessenger("reply", none).has_value());
  const auto flattened = withMessenger.Flatten();
  std::vector<std::byte> forged = *message.Flatten();
  // the field's type: 'ALGN' becomes 'MSNG' (little-endian)
  const std::uint32_t messengerType = FourCharCode("MSNG");
  std::memcpy(forged.data() + 13 + 4 + 5, &messengerType, 4);
  const auto forgedBack = BMessage::FromFlattened(forged);

  // Then
  ASSERT_TRUE(back.has_value()) << back.error().message;
  EXPECT_EQ(*back, message);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::BadData);
  EXPECT_EQ(refused.error().message, "an alignment out of range");
  EXPECT_TRUE(has);
  EXPECT_TRUE(found == none);
  EXPECT_FALSE(withMessenger.HasAlignment("reply"));
  ASSERT_FALSE(flattened.has_value());
  EXPECT_EQ(flattened.error().code, ErrorCode::NotSupported);
  ASSERT_FALSE(forgedBack.has_value());
  EXPECT_EQ(forgedBack.error().code, ErrorCode::BadData);
  EXPECT_EQ(forgedBack.error().message, "a field of type 'MSNG'");
}

TEST(MessageTest, StringListsComparingAndAppending) {
  // What is tested: AddStrings() and FindStrings(); HasSameData() of
  // messages that differ in what, in the order of their fields, and in a
  // nested message's field order, with and without ignoring the order
  // and deep; Append() of a message to one that shares a field, to
  // itself, and to one with that field in another type; PrintToStream().
  // Success criteria: The strings come back in order, FindStrings() of
  // another type is BadType. what does not count; the field order counts
  // only without ignoreFieldOrder; nested messages are compared exactly
  // unless deep. Append() adds each item to the field of its name (the
  // shared field gets both), doubles a message appended to itself, and
  // stops with BadType at a field of another type. PrintToStream() writes
  // ToString().
  // Why it matters: Haiku's BMessage offers these for ported code
  // (settings, scripting replies, tests of their own).
  //
  // Given
  const std::vector<std::string> names = {"a", "b", "c"};
  BMessage list(kWhat);
  BMessage ab(1);
  (void)ab.AddInt32("a", 1);
  (void)ab.AddString("b", "x");
  BMessage ba(2);
  (void)ba.AddString("b", "x");
  (void)ba.AddInt32("a", 1);
  BMessage outerAb(3);
  (void)outerAb.AddMessage("inner", ab);
  BMessage outerBa(3);
  (void)outerBa.AddMessage("inner", ba);
  BMessage target(4);
  (void)target.AddInt32("a", 0);
  BMessage clash(5);
  (void)clash.AddString("a", "text");

  // When
  ASSERT_TRUE(list.AddStrings("names", names).has_value());
  const auto strings = list.FindStrings("names");
  (void)list.AddInt32("number", 1);
  const auto wrongType = list.FindStrings("number");
  ASSERT_TRUE(target.Append(ab).has_value());
  BMessage doubled = ab;
  ASSERT_TRUE(doubled.Append(doubled).has_value());
  const auto clashed = clash.Append(ab);
  testing::internal::CaptureStdout();
  ab.PrintToStream();
  const std::string printed = testing::internal::GetCapturedStdout();

  // Then
  ASSERT_TRUE(strings.has_value());
  EXPECT_EQ(*strings, names);
  ASSERT_FALSE(wrongType.has_value());
  EXPECT_EQ(wrongType.error().code, ErrorCode::BadType);
  EXPECT_TRUE(ab.HasSameData(ba));
  EXPECT_FALSE(ab.HasSameData(ba, false));
  EXPECT_FALSE(ab == ba);
  EXPECT_FALSE(outerAb.HasSameData(outerBa));
  EXPECT_TRUE(outerAb.HasSameData(outerBa, true, true));
  EXPECT_FALSE(outerAb.HasSameData(outerBa, false, true));
  EXPECT_EQ(target.FindInt32("a", 0).value_or(-1), 0);
  EXPECT_EQ(target.FindInt32("a", 1).value_or(-1), 1);
  EXPECT_EQ(target.GetString("b", ""), "x");
  EXPECT_EQ(doubled.FindInt32("a", 1).value_or(-1), 1);
  EXPECT_TRUE(doubled.FindString("b", 1).has_value());
  ASSERT_FALSE(clashed.has_value());
  EXPECT_EQ(clashed.error().code, ErrorCode::BadType);
  EXPECT_EQ(printed, ab.ToString());
}

TEST(MessageTest, SystemCodesAndTheFlattenedSize) {
  // What is tested: IsSystem() of kQuitRequested ('_QRQ'), of 'TEST', of
  // '_qrq' and of '_QR1'; FlattenedSize() of a message with every
  // flattenable type and of one with a pointer.
  // Success criteria: Only '_' with three capital letters is a system
  // code; FlattenedSize() is the size Flatten() gives, and a pointer field
  // is NotSupported as in Flatten().
  // Why it matters: Haiku's code tells its own messages from the
  // system's with IsSystem(), and sizes buffers with FlattenedSize().
  //
  // Given
  const BMessage everyType = EveryType();
  BMessage withPointer(kWhat);
  int target = 0;
  (void)withPointer.AddPointer("pointer", &target);

  // When
  const auto size = everyType.FlattenedSize();
  const auto pointerSize = withPointer.FlattenedSize();

  // Then
  EXPECT_TRUE(BMessage(kQuitRequested).IsSystem());
  EXPECT_FALSE(BMessage(kWhat).IsSystem());
  EXPECT_FALSE(BMessage(FourCharCode("_qrq")).IsSystem());
  EXPECT_FALSE(BMessage(FourCharCode("_QR1")).IsSystem());
  ASSERT_TRUE(size.has_value());
  EXPECT_EQ(*size, everyType.Flatten()->size());
  ASSERT_FALSE(pointerSize.has_value());
  EXPECT_EQ(pointerSize.error().code, ErrorCode::NotSupported);
}

// A flattened message of \a levels nested levels, each with one message
// field whose item count claims all the bytes left (four per item, the
// least an item of a message takes), but holds a single item; the
// innermost message ends in \a padding bytes too many.
std::vector<std::byte> NestedCountLies(int levels, std::size_t padding) {
  // the length of each level: 30 bytes of its own and the level inside
  std::vector<std::uint32_t> lengths(static_cast<std::size_t>(levels) + 1);
  lengths.back() = static_cast<std::uint32_t>(13 + padding);
  for (std::size_t level = static_cast<std::size_t>(levels); level-- > 0;) {
    lengths[level] = 30 + lengths[level + 1];
  }
  std::vector<std::byte> data;
  data.reserve(lengths.front());
  const auto put = [&data](std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
      data.push_back(static_cast<std::byte>((value >> shift) & 0xff));
    }
  };
  const auto header = [&](std::uint32_t fieldCount) {
    for (const char c : {'N', 'G', 'M', 'S', '\x01'}) {
      data.push_back(static_cast<std::byte>(c));
    }
    put(kWhat);
    put(fieldCount);
  };
  for (std::size_t level = 0; level < static_cast<std::size_t>(levels);
       level++) {
    header(1);
    put(1);
    data.push_back(std::byte{'m'});
    put(static_cast<std::uint32_t>(BTypeCode::Message));
    put((4 + lengths[level + 1]) / 4);
    put(lengths[level + 1]);
  }
  header(0);
  data.resize(data.size() + padding);
  return data;
}

// Reads NestedCountLies() of 60 levels and 4 MiB with the address space
// limited to 256 MiB more than the process maps; 0 if it is refused as bad
// data without running out of memory.
int ReadNestedCountLies() {
  const std::vector<std::byte> data =
      NestedCountLies(60, static_cast<std::size_t>(4 * 1024 * 1024));
  if (!test::LimitAddressSpace(static_cast<std::size_t>(256 * 1024 * 1024))) {
    return 2;
  }
  const auto message = BMessage::FromFlattened(data);
  if (message.has_value() || message.error().code != ErrorCode::BadData) {
    return 3;
  }
  return 0;
}

TEST(MessageTest, ForgedItemCountsReserveLittle) {
  // What is tested: FromFlattened() of a 4 MiB message nested 60 levels
  // deep whose item counts each claim a quarter of the bytes left, in a
  // death test's child whose address space has 256 MiB to spare.
  // Success criteria: It is refused as BadData; the child does not run
  // out of memory.
  // Why it matters: Remote control reads frames of up to 16 MiB from
  // other processes. A reservation by the forged counts took about ten
  // times the bytes on every level, gigabytes in all, and std::bad_alloc
  // ended the process.
  //
  // Given
  if (!test::CanLimitAddressSpace()) {
    GTEST_SKIP() << "the address space cannot be limited here";
  }
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(std::_Exit(ReadNestedCountLies()), ::testing::ExitedWithCode(0),
              "");
}

// A flattened message with \a count bool fields "f0000000", "f0000001",
// ...; the last one repeats the first name if \a repeatFirst.
std::vector<std::byte> ManyFields(std::uint32_t count, bool repeatFirst) {
  std::vector<std::byte> data;
  const auto put = [&data](std::string_view bytes) {
    for (const char byte : bytes) {
      data.push_back(static_cast<std::byte>(byte));
    }
  };
  const auto put32 = [&data](std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
      data.push_back(static_cast<std::byte>((value >> shift) & 0xff));
    }
  };
  put(std::string_view("NGMS\x01", 5));
  put32(FourCharCode("MANY"));
  put32(count);
  for (std::uint32_t f = 0; f < count; f++) {
    const std::uint32_t number = repeatFirst && f == count - 1 ? 0u : f;
    std::string name = std::to_string(number);
    // Readable test data.
    // NOLINTNEXTLINE(performance-inefficient-string-concatenation)
    name = "f" + std::string(7 - name.size(), '0') + name;
    put32(static_cast<std::uint32_t>(name.size()));
    put(name);
    put32(static_cast<std::uint32_t>(BTypeCode::Bool));
    put32(1);
    data.push_back(std::byte{1});
  }
  return data;
}

TEST(MessageTest, ManyFieldsUnflattenInLinearTime) {
  // What is tested: FromFlattened() of a forged message with 200000
  // fields of distinct names, and of the same message whose last name
  // repeats the first.
  // Success criteria: Both take less than 30 s together (linear: about
  // 0.2 s optimized, 6 s in the Debug build with coverage instrumentation
  // of the docs workflow); the first gives all 200000 fields, the second
  // is refused as BadData.
  // Why it matters: Remote control reads frames of up to 16 MiB from
  // other processes, room for about a million fields. The check for a
  // repeated name compared every name with all before it, about 5 * 10^11
  // comparisons, minutes in which the remote thread was stuck and the
  // application could not end; 30 s still tells that apart in every
  // configuration the CI builds.
  //
  // Given
  constexpr std::uint32_t kFields = 200000;
  const std::vector<std::byte> distinct = ManyFields(kFields, false);
  const std::vector<std::byte> repeated = ManyFields(kFields, true);

  // When
  const auto start = std::chrono::steady_clock::now();
  const std::expected<BMessage, Error> read = BMessage::FromFlattened(distinct);
  const std::expected<BMessage, Error> refused =
      BMessage::FromFlattened(repeated);
  const auto took = std::chrono::steady_clock::now() - start;

  // Then
  EXPECT_LT(took, std::chrono::seconds(30));
  ASSERT_TRUE(read.has_value());
  EXPECT_EQ(read->CountNames(), static_cast<std::int32_t>(kFields));
  EXPECT_TRUE(read->GetBool("f0199999", false));
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::BadData);
}

}  // namespace
