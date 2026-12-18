/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/locale/private/plural_forms.hpp>

#include <libngui/error.hpp>

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace ngui::locale {

namespace {

constexpr int max_depth = 64;
constexpr std::size_t max_nodes = 512;

// A condition as the formula's value: 1 if true, 0 if not.
std::uint64_t truth(bool condition) { return condition ? 1 : 0; }

}  // namespace

// A recursive descent parser of the formula, in C's precedence.
class details::PluralForms::Parser {
 public:
  Parser(std::string_view text, std::vector<Node>* nodes)
      : text_(text), nodes_(nodes) {}

  // The whole formula; false if it is none.
  bool parse(std::uint32_t* root) {
    if (!choice(root)) {
      return false;
    }
    skip();
    return position_ == text_.size();
  }

 private:
  using Kind = Node::Kind;

  void skip() {
    while (position_ < text_.size() &&
           std::isspace(static_cast<unsigned char>(text_[position_])) != 0) {
      position_++;
    }
  }

  // Takes \a token if it comes next.
  bool take(std::string_view token) {
    skip();
    if (text_.substr(position_, token.size()) != token) {
      return false;
    }
    position_ += token.size();
    return true;
  }

  bool add(Node node, std::uint32_t* index) {
    if (nodes_->size() >= max_nodes) {
      return false;
    }
    *index = static_cast<std::uint32_t>(nodes_->size());
    nodes_->push_back(node);
    return true;
  }

  bool binary(Kind kind, std::uint32_t left, std::uint32_t right,
              std::uint32_t* index) {
    Node node;
    node.kind = kind;
    node.operands[0] = left;
    node.operands[1] = right;
    return add(node, index);
  }

  // condition ? a : b
  bool choice(std::uint32_t* index) {
    if (++depth_ > max_depth) {
      return false;
    }
    std::uint32_t condition = 0;
    bool ok = disjunction(&condition);
    if (ok && take("?")) {
      std::uint32_t yes = 0;
      std::uint32_t no = 0;
      ok = choice(&yes) && take(":") && choice(&no);
      if (ok) {
        Node node;
        node.kind = Kind::choice;
        node.operands[0] = condition;
        node.operands[1] = yes;
        node.operands[2] = no;
        ok = add(node, index);
      }
    } else {
      *index = condition;
    }
    depth_--;
    return ok;
  }

  bool disjunction(std::uint32_t* index) {
    if (!conjunction(index)) {
      return false;
    }
    while (take("||")) {
      std::uint32_t right = 0;
      if (!conjunction(&right) ||
          !binary(Kind::logical_or, *index, right, index)) {
        return false;
      }
    }
    return true;
  }

  bool conjunction(std::uint32_t* index) {
    if (!equality(index)) {
      return false;
    }
    while (take("&&")) {
      std::uint32_t right = 0;
      if (!equality(&right) ||
          !binary(Kind::logical_and, *index, right, index)) {
        return false;
      }
    }
    return true;
  }

  bool equality(std::uint32_t* index) {
    if (!relation(index)) {
      return false;
    }
    while (true) {
      Kind kind{};
      if (take("==")) {
        kind = Kind::equal;
      } else if (take("!=")) {
        kind = Kind::not_equal;
      } else {
        return true;
      }
      std::uint32_t right = 0;
      if (!relation(&right) || !binary(kind, *index, right, index)) {
        return false;
      }
    }
  }

  bool relation(std::uint32_t* index) {
    if (!sum(index)) {
      return false;
    }
    while (true) {
      Kind kind{};
      if (take("<=")) {
        kind = Kind::less_equal;
      } else if (take(">=")) {
        kind = Kind::greater_equal;
      } else if (take("<")) {
        kind = Kind::less;
      } else if (take(">")) {
        kind = Kind::greater;
      } else {
        return true;
      }
      std::uint32_t right = 0;
      if (!sum(&right) || !binary(kind, *index, right, index)) {
        return false;
      }
    }
  }

  bool sum(std::uint32_t* index) {
    if (!product(index)) {
      return false;
    }
    while (true) {
      Kind kind{};
      if (take("+")) {
        kind = Kind::add;
      } else if (take("-")) {
        kind = Kind::subtract;
      } else {
        return true;
      }
      std::uint32_t right = 0;
      if (!product(&right) || !binary(kind, *index, right, index)) {
        return false;
      }
    }
  }

  bool product(std::uint32_t* index) {
    if (!unary(index)) {
      return false;
    }
    while (true) {
      Kind kind{};
      if (take("*")) {
        kind = Kind::multiply;
      } else if (take("/")) {
        kind = Kind::divide;
      } else if (take("%")) {
        kind = Kind::remainder;
      } else {
        return true;
      }
      std::uint32_t right = 0;
      if (!unary(&right) || !binary(kind, *index, right, index)) {
        return false;
      }
    }
  }

  bool unary(std::uint32_t* index) {
    if (++depth_ > max_depth) {
      return false;
    }
    bool ok = false;
    if (take("!")) {
      std::uint32_t operand = 0;
      if (unary(&operand)) {
        Node node;
        node.kind = Kind::logical_not;
        node.operands[0] = operand;
        ok = add(node, index);
      }
      depth_--;
      return ok;
    }
    ok = primary(index);
    depth_--;
    return ok;
  }

  bool primary(std::uint32_t* index) {
    skip();
    if (take("(")) {
      return choice(index) && take(")");
    }
    if (take("n")) {
      Node node;
      node.kind = Kind::variable;
      return add(node, index);
    }
    if (position_ >= text_.size() ||
        std::isdigit(static_cast<unsigned char>(text_[position_])) == 0) {
      return false;
    }
    std::uint64_t value = 0;
    while (position_ < text_.size() &&
           std::isdigit(static_cast<unsigned char>(text_[position_])) != 0) {
      // large numbers saturate
      const auto digit = static_cast<std::uint64_t>(text_[position_] - '0');
      value =
          value > (UINT64_MAX - digit) / 10 ? UINT64_MAX : (value * 10) + digit;
      position_++;
    }
    Node node;
    node.kind = Kind::number;
    node.value = value;
    return add(node, index);
  }

  std::string_view text_;
  std::size_t position_ = 0;
  int depth_ = 0;
  std::vector<Node>* nodes_;
};

std::expected<details::PluralForms, Error> details::PluralForms::parse(
    std::string_view header) {
  // "nplurals=N; plural=EXPRESSION;"
  const std::size_t count_at = header.find("nplurals=");
  const std::size_t formula_at = header.find(
      "plural=", count_at == std::string_view::npos ? 0 : count_at + 9);
  if (count_at == std::string_view::npos ||
      formula_at == std::string_view::npos) {
    return failure(ErrorCode::bad_data, "no plural rule");
  }

  std::size_t count = 0;
  std::size_t i = count_at + 9;
  while (i < header.size() && header[i] == ' ') {
    i++;
  }
  const std::size_t digits = i;
  while (i < header.size() &&
         std::isdigit(static_cast<unsigned char>(header[i])) != 0 &&
         count <= max_forms) {
    count = count * 10 + static_cast<std::size_t>(header[i] - '0');
    i++;
  }
  if (i == digits || count == 0 || count > max_forms) {
    return failure(ErrorCode::bad_data, "a plural rule needs 1 to 16 forms");
  }

  std::string_view formula = header.substr(formula_at + 7);
  formula = formula.substr(0, formula.find_first_of(";\n"));

  details::PluralForms forms;
  forms.count_ = count;
  std::uint32_t root = 0;
  Parser parser(formula, &forms.nodes_);
  // a node comes after its operands, so the root is the last
  if (!parser.parse(&root) || root + 1 != forms.nodes_.size()) {
    return failure(ErrorCode::bad_data, "the plural formula cannot be read");
  }
  return forms;
}

std::size_t details::PluralForms::count() const { return count_; }

std::size_t details::PluralForms::form_for(std::uint64_t n) const {
  // without a formula, the plural of English and of Haiku's catalogs
  std::uint64_t form = n != 1 ? 1 : 0;
  if (!nodes_.empty()) {
    form = evaluate(static_cast<std::uint32_t>(nodes_.size() - 1), n);
  }
  return form < count_ ? static_cast<std::size_t>(form) : count_ - 1;
}

std::uint64_t details::PluralForms::evaluate(std::uint32_t index,
                                             std::uint64_t n) const {
  const Node& node = nodes_[index];
  const auto operand = [&](std::size_t i) {
    return evaluate(node.operands.at(i), n);
  };
  switch (node.kind) {
    case Node::Kind::number:
      return node.value;
    case Node::Kind::variable:
      return n;
    case Node::Kind::logical_not:
      return truth(operand(0) == 0);
    case Node::Kind::multiply:
      return operand(0) * operand(1);
    case Node::Kind::divide: {
      const std::uint64_t divisor = operand(1);
      return divisor == 0 ? 0 : operand(0) / divisor;
    }
    case Node::Kind::remainder: {
      const std::uint64_t divisor = operand(1);
      return divisor == 0 ? 0 : operand(0) % divisor;
    }
    case Node::Kind::add:
      return operand(0) + operand(1);
    case Node::Kind::subtract:
      return operand(0) - operand(1);
    case Node::Kind::less:
      return truth(operand(0) < operand(1));
    case Node::Kind::greater:
      return truth(operand(0) > operand(1));
    case Node::Kind::less_equal:
      return truth(operand(0) <= operand(1));
    case Node::Kind::greater_equal:
      return truth(operand(0) >= operand(1));
    case Node::Kind::equal:
      return truth(operand(0) == operand(1));
    case Node::Kind::not_equal:
      return truth(operand(0) != operand(1));
    case Node::Kind::logical_and:
      return truth(operand(0) != 0 && operand(1) != 0);
    case Node::Kind::logical_or:
      return truth(operand(0) != 0 || operand(1) != 0);
    case Node::Kind::choice:
      return operand(0) != 0 ? operand(1) : operand(2);
  }
  return 0;
}

}  // namespace ngui::locale
