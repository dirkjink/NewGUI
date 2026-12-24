// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The main of ngui::testkit_main: GoogleTest's, plus the snapshot arguments
// --update-snapshots, --snapshot-dir= and --snapshot-report-dir=
// (specification 20.5).

#include <libngui/test/snapshot.hpp>

#include <gtest/gtest.h>

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  ngui::test::consume_snapshot_flags(argc, argv, ngui::test::snapshots());
  return RUN_ALL_TESTS();
}
