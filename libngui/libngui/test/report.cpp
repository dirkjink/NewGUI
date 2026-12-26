// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/test/private/report.hpp>

#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace ngui::test {

namespace {

std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.push_back(text.substr(start));
      break;
    }
    lines.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

const char* const style =
    "<style>"
    "body{font-family:sans-serif;margin:16px;background:#fff;color:#222}"
    "h1{font-size:18px}p{font-size:14px}"
    ".images{display:flex;flex-wrap:wrap;gap:16px}"
    "figure{margin:0}figcaption{font-size:13px;margin-bottom:4px}"
    "img{image-rendering:pixelated;border:1px solid #888;background:"
    "repeating-conic-gradient(#ddd 0 25%,#fff 0 50%) 0 0/16px 16px}"
    "pre{font-size:12px;line-height:1.35;overflow-x:auto}"
    ".del{background:#fdd}.ins{background:#dfd}"
    "</style>";

bool write_page(const std::filesystem::path& page, const std::string& title,
                const std::string& body) {
  std::ofstream file(page, std::ios::binary | std::ios::trunc);
  file << "<!doctype html>\n<html><head><meta charset=\"utf-8\"><title>"
       << details::escape_html(title) << "</title>" << style
       << "</head><body>\n<h1>" << details::escape_html(title) << "</h1>\n"
       << body << "</body></html>\n";
  return static_cast<bool>(file);
}

// An image at 4 × its size if it is small, so that single pixels show.
std::string figure(const std::string& caption, const std::string& file,
                   const Image& image) {
  const std::int32_t zoom =
      image.width() <= 256 && image.height() <= 256 ? 4 : 1;
  return "<figure><figcaption>" + details::escape_html(caption) +
         "</figcaption><img src=\"" + details::escape_html(file) +
         "\" width=\"" + std::to_string(image.width() * zoom) + "\" height=\"" +
         std::to_string(image.height() * zoom) + "\"></figure>\n";
}

}  // namespace

std::string details::escape_html(std::string_view text) {
  std::string escaped;
  escaped.reserve(text.size());
  for (const char c : text) {
    switch (c) {
      case '&':
        escaped += "&amp;";
        break;
      case '<':
        escaped += "&lt;";
        break;
      case '>':
        escaped += "&gt;";
        break;
      case '"':
        escaped += "&quot;";
        break;
      default:
        escaped += c;
    }
  }
  return escaped;
}

std::vector<details::DiffLine> details::diff_lines(std::string_view reference,
                                                   std::string_view actual) {
  const std::vector<std::string_view> a = split_lines(reference);
  const std::vector<std::string_view> b = split_lines(actual);
  std::vector<details::DiffLine> diff;
  constexpr std::size_t max_lines = 4000;
  if (a.size() > max_lines || b.size() > max_lines) {
    for (const std::string_view line : a) {
      diff.push_back({.kind = '-', .text = std::string(line)});
    }
    for (const std::string_view line : b) {
      diff.push_back({.kind = '+', .text = std::string(line)});
    }
    return diff;
  }

  // common[i][j]: length of the longest common subsequence of a[i..] and
  // b[j..].
  const std::size_t width = b.size() + 1;
  std::vector<std::uint32_t> common((a.size() + 1) * width, 0);
  for (std::size_t i = a.size(); i-- > 0;) {
    for (std::size_t j = b.size(); j-- > 0;) {
      common[(i * width) + j] = a[i] == b[j]
                                    ? common[((i + 1) * width) + j + 1] + 1
                                    : std::max(common[((i + 1) * width) + j],
                                               common[(i * width) + j + 1]);
    }
  }
  std::size_t i = 0;
  std::size_t j = 0;
  while (i < a.size() || j < b.size()) {
    if (i < a.size() && j < b.size() && a[i] == b[j]) {
      diff.push_back({.kind = ' ', .text = std::string(a[i])});
      i++;
      j++;
    } else if (i < a.size() &&
               (j == b.size() ||
                common[((i + 1) * width) + j] >= common[(i * width) + j + 1])) {
      // Removed lines before added ones, as diff -u shows a change.
      diff.push_back({.kind = '-', .text = std::string(a[i])});
      i++;
    } else {
      diff.push_back({.kind = '+', .text = std::string(b[j])});
      j++;
    }
  }
  return diff;
}

std::filesystem::path details::write_image_report(
    const std::filesystem::path& directory, const std::string& stem,
    const Image* reference, const Image& actual,
    const ImageComparison* comparison, std::string_view summary) {
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) {
    return {};
  }

  std::string body =
      "<p>" + details::escape_html(summary) + "</p>\n<div class=\"images\">\n";
  const auto add = [&](const char* what, const Image& image) {
    const std::string file = stem + "." + what + ".png";
    if (!image.is_empty() && write_png(image, directory / file).has_value()) {
      body += figure(what, file, image);
    }
  };
  if (reference != nullptr) {
    add("reference", *reference);
  }
  add("actual", actual);
  if (comparison != nullptr) {
    add("difference", comparison->difference);
  }
  body += "</div>\n";
  if (comparison != nullptr) {
    body +=
        "<p>Difference: light gray where the pixels are equal, orange where "
        "they"
        " differ within the tolerance of one component, red beyond it.</p>\n";
  }

  const std::filesystem::path page = directory / (stem + ".html");
  return write_page(page, stem, body) ? page : std::filesystem::path();
}

std::filesystem::path details::write_text_report(
    const std::filesystem::path& directory, const std::string& stem,
    std::string_view extension, const std::string* reference,
    std::string_view actual) {
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) {
    return {};
  }

  const std::string actual_file = stem + ".actual." + std::string(extension);
  {
    std::ofstream file(directory / actual_file,
                       std::ios::binary | std::ios::trunc);
    file.write(actual.data(), static_cast<std::streamsize>(actual.size()));
  }

  std::string body =
      reference == nullptr
          ? "<p>No reference. The result:</p>\n"
          : "<p>Line diff: <span class=\"del\">− reference</span>,"
            " <span class=\"ins\">+ result</span>.</p>\n";
  body += "<p>Result as a file: <a href=\"" +
          details::escape_html(actual_file) + "\">" +
          details::escape_html(actual_file) + "</a></p>\n<pre>";
  for (const details::DiffLine& line :
       details::diff_lines(reference != nullptr ? *reference : "", actual)) {
    const char* css_class = nullptr;
    if (line.kind == '-') {
      css_class = "del";
    } else if (line.kind == '+') {
      css_class = "ins";
    }
    body += css_class != nullptr
                ? std::string("<span class=\"") + css_class + "\">"
                : "";
    body += line.kind;
    body += ' ';
    body += details::escape_html(line.text);
    body += css_class != nullptr ? "</span>\n" : "\n";
  }
  body += "</pre>\n";

  const std::filesystem::path page = directory / (stem + ".html");
  return write_page(page, stem, body) ? page : std::filesystem::path();
}

}  // namespace ngui::test
