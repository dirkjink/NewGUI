/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Flags: a set of the values of a flag enumeration.

#include <concepts>
#include <type_traits>

namespace ngui {

/// An enumeration Flags accepts: an unsigned `enum class` that opted in with
/// LIBNGUI_FLAG_ENUM(). The opt-in is found by argument-dependent lookup, so it
/// works for enumerations in any namespace.
template <typename E>
concept flag_enum =
    std::is_enum_v<E> && std::is_unsigned_v<std::underlying_type_t<E>> &&
    requires(E flag) {
      { ngui_is_flag_enum(flag) } -> std::same_as<bool>;
    };

/// A type-safe set of bit flags over the enumeration \a E. Replaces Haiku's
/// anonymous `B_` constants combined with `|` (CONVENTION.md, section N2.5;
/// specification 18.3, L5): `ControlStateFlags state = ControlState::focused |
/// ControlState::clicked;`.
///
/// Trivially copyable; the value is the bitwise or of the contained flags.
template <flag_enum E>
class Flags {
 public:
  /// The underlying integer type of \a E.
  using Underlying = std::underlying_type_t<E>;

  /// The empty set.
  constexpr Flags() = default;
  /// The set with the single \a flag; implicit, so that an `E` converts.
  /// \param flag The flag to contain; may itself combine several bits.
  // NOLINTNEXTLINE(google-explicit-constructor): an E is a set of one flag
  constexpr Flags(E flag);

  /// The set whose value is \a bits.
  /// \param bits The raw bit value; bits without an enumerator are kept.
  /// \return The set with exactly \a bits.
  static constexpr Flags from_raw(Underlying bits);
  /// The bitwise or of all contained flags.
  /// \return The raw bit value; 0 for the empty set.
  [[nodiscard]] constexpr Underlying raw() const;

  /// All bits of \a flag are set.
  /// \param flag The flag to test.
  /// \return true if every bit of \a flag is in the set.
  [[nodiscard]] constexpr bool has(E flag) const;
  /// At least one bit of \a other is set.
  /// \param other The flags to test.
  /// \return true if the set shares at least one bit with \a other; false if
  /// \a other is empty.
  [[nodiscard]] constexpr bool has_any(Flags other) const;
  /// No bit is set.
  /// \return true if the set is empty.
  [[nodiscard]] constexpr bool is_empty() const;

  /// Sets the bits of \a flag, or clears them if \a on is false.
  /// \param flag The flag to change.
  /// \param on true to set the bits of \a flag, false to clear them.
  /// \return This set, for chaining.
  constexpr Flags& set(E flag, bool on = true);
  /// Clears the bits of \a flag.
  /// \param flag The flag to remove.
  /// \return This set, for chaining.
  constexpr Flags& clear(E flag);

  /// The same bits are set.
  /// \param other The set to compare with.
  /// \return true if both sets have the same raw value.
  constexpr bool operator==(const Flags& other) const = default;
  /// Union.
  /// \param other The set to combine with.
  /// \return The flags in this set or in \a other.
  constexpr Flags operator|(Flags other) const;
  /// Intersection.
  /// \param other The set to intersect with.
  /// \return The flags in both this set and \a other.
  constexpr Flags operator&(Flags other) const;
  /// Symmetric difference.
  /// \param other The set to compare with.
  /// \return The flags in exactly one of this set and \a other.
  constexpr Flags operator^(Flags other) const;
  /// Complement over all bits of #Underlying.
  /// \return The set with every bit flipped, including bits without an
  /// enumerator.
  constexpr Flags operator~() const;
  /// Adds the flags of \a other.
  /// \param other The flags to add.
  /// \return This set.
  constexpr Flags& operator|=(Flags other);
  /// Keeps only the flags also in \a other.
  /// \param other The flags to keep.
  /// \return This set.
  constexpr Flags& operator&=(Flags other);
  /// Toggles the flags of \a other.
  /// \param other The flags to toggle.
  /// \return This set.
  constexpr Flags& operator^=(Flags other);

 private:
  Underlying bits_ = 0;
};

template <flag_enum E>
constexpr Flags<E>::Flags(E flag) : bits_(static_cast<Underlying>(flag)) {}

template <flag_enum E>
constexpr Flags<E> Flags<E>::from_raw(Underlying bits) {
  Flags flags;
  flags.bits_ = bits;
  return flags;
}

template <flag_enum E>
constexpr typename Flags<E>::Underlying Flags<E>::raw() const {
  return bits_;
}

template <flag_enum E>
constexpr bool Flags<E>::has(E flag) const {
  const auto bits = static_cast<Underlying>(flag);
  return (bits_ & bits) == bits;
}

template <flag_enum E>
constexpr bool Flags<E>::has_any(Flags other) const {
  return (bits_ & other.bits_) != 0;
}

template <flag_enum E>
constexpr bool Flags<E>::is_empty() const {
  return bits_ == 0;
}

template <flag_enum E>
constexpr Flags<E>& Flags<E>::set(E flag, bool on) {
  if (on) {
    bits_ |= static_cast<Underlying>(flag);
  } else {
    bits_ &= static_cast<Underlying>(~static_cast<Underlying>(flag));
  }
  return *this;
}

template <flag_enum E>
constexpr Flags<E>& Flags<E>::clear(E flag) {
  return set(flag, false);
}

template <flag_enum E>
constexpr Flags<E> Flags<E>::operator|(Flags other) const {
  return from_raw(static_cast<Underlying>(bits_ | other.bits_));
}

template <flag_enum E>
constexpr Flags<E> Flags<E>::operator&(Flags other) const {
  return from_raw(static_cast<Underlying>(bits_ & other.bits_));
}

template <flag_enum E>
constexpr Flags<E> Flags<E>::operator^(Flags other) const {
  return from_raw(static_cast<Underlying>(bits_ ^ other.bits_));
}

template <flag_enum E>
constexpr Flags<E> Flags<E>::operator~() const {
  return from_raw(static_cast<Underlying>(~bits_));
}

template <flag_enum E>
constexpr Flags<E>& Flags<E>::operator|=(Flags other) {
  bits_ |= other.bits_;
  return *this;
}

template <flag_enum E>
constexpr Flags<E>& Flags<E>::operator&=(Flags other) {
  bits_ &= other.bits_;
  return *this;
}

template <flag_enum E>
constexpr Flags<E>& Flags<E>::operator^=(Flags other) {
  bits_ ^= other.bits_;
  return *this;
}

}  // namespace ngui

/// Opts the `enum class` \a E into ngui::Flags and makes `E | E` give a
/// `Flags<E>`. Place it in the namespace of \a E, right after the
/// enumeration; the enumerators are bit masks:
///
/// \code
/// enum class ControlState : uint32_t {
///     focused = 1u << 0,
///     clicked = 1u << 1
/// };
/// LIBNGUI_FLAG_ENUM(ControlState)
///
/// using ControlStateFlags = ngui::Flags<ControlState>;
/// \endcode
// A macro: it declares the operator in the namespace of E, where
// argument-dependent lookup finds it; E is a type in a declaration.
// NOLINTBEGIN(bugprone-macro-parentheses,cppcoreguidelines-macro-usage)
#define LIBNGUI_FLAG_ENUM(E)                                            \
  [[maybe_unused]] constexpr bool ngui_is_flag_enum(E) { return true; } \
  constexpr ::ngui::Flags<E> operator|(E first, E second) {             \
    return ::ngui::Flags<E>(first) | ::ngui::Flags<E>(second);          \
  }
// NOLINTEND(bugprone-macro-parentheses,cppcoreguidelines-macro-usage)
