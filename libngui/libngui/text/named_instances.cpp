/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/private/named_instances.hpp>

#include <libngui/text/private/harfbuzz_holders.hpp>

#include <hb-ot.h>
#include <hb.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ngui::text::details {

namespace {

// The systems give the values as they are in the file, 16.16 fixed point, but
// may have calculated with them.
constexpr float tolerance = 0.01F;

// FontLocation::face_index has 16 bits for the instance, and the backends take
// it as a signed number.
constexpr unsigned int most_instances = 0x7fff;

constexpr std::uint32_t optical_size = HB_TAG('o', 'p', 's', 'z');

bool same_values(const NamedInstances& font, std::span<const float> instance,
                 std::span<const float> wanted, bool with_optical_size) {
  for (std::size_t i = 0; i < font.axes.size(); i++) {
    if (!with_optical_size && font.axes[i].tag == optical_size) {
      continue;
    }
    if (!(std::abs(instance[i] - wanted[i]) <= tolerance)) {
      return false;
    }
  }
  return true;
}

}  // namespace

NamedInstances read_named_instances(const std::string& path,
                                    std::uint32_t index) {
  NamedInstances font;
  const HbBlob blob(hb_blob_create_from_file_or_fail(path.c_str()));
  if (blob == nullptr || index >= hb_face_count(blob.get())) {
    return font;
  }
  const HbFace face(hb_face_create(blob.get(), index));
  unsigned int axis_count = hb_ot_var_get_axis_count(face.get());
  std::vector<hb_ot_var_axis_info_t> axes(axis_count);
  (void)hb_ot_var_get_axis_infos(face.get(), 0, &axis_count, axes.data());
  axes.resize(axis_count);
  for (const hb_ot_var_axis_info_t& axis : axes) {
    font.axes.push_back({.tag = axis.tag, .value = axis.default_value});
  }
  if (axes.empty()) {
    return font;
  }
  const unsigned int count =
      std::min(hb_ot_var_get_named_instance_count(face.get()), most_instances);
  for (unsigned int i = 0; i < count; i++) {
    std::vector<float> values(axes.size());
    unsigned int length = axis_count;
    (void)hb_ot_var_named_instance_get_design_coords(face.get(), i, &length,
                                                     values.data());
    font.instances.push_back(std::move(values));
  }
  return font;
}

std::optional<std::uint32_t> find_named_instance(
    const NamedInstances& font, std::span<const AxisValue> values) {
  std::vector<float> defaults;
  std::vector<float> wanted;
  for (const AxisValue& axis : font.axes) {
    defaults.push_back(axis.value);
    const auto given = std::ranges::find(values, axis.tag, &AxisValue::tag);
    wanted.push_back(given != values.end() ? given->value : axis.value);
  }
  for (const bool with_optical_size : {true, false}) {
    if (same_values(font, defaults, wanted, with_optical_size)) {
      return 0;
    }
    std::uint32_t number = 0;
    for (const std::vector<float>& instance : font.instances) {
      number++;
      if (same_values(font, instance, wanted, with_optical_size)) {
        return number;
      }
    }
  }
  return std::nullopt;
}

}  // namespace ngui::text::details
