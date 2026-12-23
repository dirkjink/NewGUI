#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Verify the ADR-146 grammar: build an LALR(1) parser (fails on any conflict),
parse the ADR's own example, and run positive and negative cases."""
import re
import sys
from pathlib import Path

from lark import Lark
from lark.exceptions import LarkError

HERE = Path(__file__).parent
ADR = Path(sys.argv[1])

RESERVED = {"import", "export", "property", "bind", "on", "signal", "if", "for",
            "template", "in", "out", "self", "parent", "null"}

# Construction raises GrammarError on any shift/reduce or reduce/reduce conflict.
parser = Lark((HERE / "ngui.lark").read_text(), parser="lalr", lexer="basic")
print("LALR(1) table built without conflicts")


def parse(src: str):
    tree = parser.parse(src)
    for tok in tree.scan_values(lambda t: getattr(t, "type", None) == "IDENT"):
        if str(tok) in RESERVED:
            raise LarkError(f"reserved word used as identifier: {tok} at line {tok.line}")
    return tree


# 1. The example embedded in the ADR must parse.
adr_text = ADR.read_text()
m = re.search(r"### Example\s+```text\n(.*?)```", adr_text, re.S)
assert m, "example block not found in ADR"
parse(m.group(1))
print("ADR example: ok")

VALID = {
    "values": """
using ngui 1;
component W : Window {
  flags: not_zoomable | not_minimizable;
  min_size: size(400px, 300.5px,);
  focus_order: [find_edit, case_check,];
  offset: -12;
  ratio: 0.25;
  enabled: false;
  title: "Tab\\t and \\u{1F600} \\"quoted\\"";
  /* block
     comment ** with stars */
  Label {}
}
""",
    "several components and usings": """
using ngui 1;
using myapp 2;
translation_context "Dialogs";
component SearchBar : HGroup { TextField query {} Button go { message: 'GO  '; } }
component Main : Window { SearchBar bar {} }
""",
    "namespace declarations": """
using ngui 1;
namespace MyApp::detail::ui2;
translation_context "Main";
component Main : Window {}
""",
    "namespace with one part, after the context": """
using ngui 1;
translation_context "Main";
namespace myapp;
component Main : Window {}
""",
    "file and documentation comments": """
//! Copyright 2026, Example Authors.
//! SPDX-License-Identifier: MIT
// an ordinary comment between file comments and the first using
using ngui 1;
//// four slashes: an ordinary comment
/** an ordinary block comment */
/// First line of the documentation.
///
/// @brief Paragraph after an empty documentation line.
component Main : Window {
  /// Documents the member query.
  TextField query {}
}
""",
    "ordinary comments where no declaration follows":
        "using ngui 1;\ncomponent W : Window { title: 1; //// four slashes\n /** block */ }",
    "notations of the schema section": """
using ngui 1;
component Content : VGroup {
  spacing: 0px;
  Strut { length: 6px; }
  MenuBar { Menu { label: _("File"); MenuItem { label: _("New"); shortcut: ["N", shift]; } } }
  TabView tabs {
    selected_page: general_page;
    Grid general_page {
      insets: [half_item, 0px, 0px, 0px];
      layout { tab_label: _("General"); }
      TextField name_field {
        explicit_max_size: size(200px, unset);
        layout { row: 0; label_column: 0; column: 1; }
      }
    }
  }
  ColumnListView { StringColumn { title: _("Kind"); width: 110px; layout { field: 3; } } }
  TextView notes { focus: true; }
  Button apply_button { default: true; label: _("Apply"); }
}
""",
    "empty bodies and empty lists": """
using ngui 1;
component E : Window { VGroup { Glue {} } items: []; size: size(); }
""",
}

INVALID = {
    "missing semicolon": 'using ngui 1;\ncomponent W : Window { title: "x" }',
    "lowercase type": "using ngui 1;\ncomponent W : Window { button {} }",
    "reserved word as property": "using ngui 1;\ncomponent W : Window { property: 1; }",
    "keyword as property": "using ngui 1;\ncomponent W : Window { layout: 1; }",
    "three-character FourCC": "using ngui 1;\ncomponent W : Window { message: 'ABC'; }",
    "no using declaration": "component W : Window {}",
    "using after component": "using ngui 1;\ncomponent W : Window {}\nusing ngui 1;",
    "newline in string": 'using ngui 1;\ncomponent W : Window { title: "a\nb"; }',
    "nested block comment": "using ngui 1;\n/* a /* b */ c */\ncomponent W : Window {}",
    "object as value": "using ngui 1;\ncomponent W : Window { child: Image {}; }",
    "context form with one argument": 'using ngui 1;\ncomponent W : Window { label: C_("x"); }',
    "whitespace before unit": "using ngui 1;\ncomponent W : Window { width: 8 px; }",
    "namespace with single colon": "using ngui 1;\nnamespace myapp:ui;\ncomponent W : Window {}",
    "namespace with leading scope": "using ngui 1;\nnamespace ::myapp;\ncomponent W : Window {}",
    "namespace with trailing scope": "using ngui 1;\nnamespace myapp::;\ncomponent W : Window {}",
    "namespace as string": 'using ngui 1;\nnamespace "myapp";\ncomponent W : Window {}',
    "namespace after component": "using ngui 1;\ncomponent W : Window {}\nnamespace myapp;",
    "namespace as property name": "using ngui 1;\ncomponent W : Window { namespace: 1; }",
    "documentation comment before a property": "using ngui 1;\ncomponent W : Window { /// doc\n title: 1; }",
    "documentation comment before using": "/// doc\nusing ngui 1;\ncomponent W : Window {}",
    "file comment after using": "using ngui 1;\n//! late\ncomponent W : Window {}",
    "documentation comment before layout block": "using ngui 1;\ncomponent W : Window { Label { /// doc\n layout { row: 0; } } }",
    "documentation comment at end of body": "using ngui 1;\ncomponent W : Window { Label {} /// dangling\n}",
    "layout block with child": "using ngui 1;\ncomponent W : Window { Label { layout { Glue {} } } }",
}

failures = 0
for name, src in VALID.items():
    try:
        parse(src)
        print(f"valid   ok   : {name}")
    except LarkError as e:
        failures += 1
        print(f"valid   FAIL : {name}: {e}")

for name, src in INVALID.items():
    try:
        parse(src)
        failures += 1
        print(f"invalid FAIL : {name} was accepted")
    except LarkError:
        print(f"invalid ok   : {name} rejected")

print("failures:", failures)
sys.exit(1 if failures else 0)
