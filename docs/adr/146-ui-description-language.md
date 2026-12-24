# ADR-146: UI description language compiled to C++

**Status:** Proposed  
**Date:** 2026-12-18  
**Deciders:** Maintainer  
**Related:** ADR-062 (the layouts and symbolic spacing the language describes), ADR-021 (the what codes controls send),
ADR-082 (the view names scripting relies on), ADR-049 (the catalogs translated strings end up in), ADR-134 (the names
of the vocabulary), ADR-015 (the ownership rules of the generated code), ADR-016 (no global objects in generated
code), ADR-142 (why the vocabulary still changes in 0.x), ADR-085 (the SVG export of the rendered appearance),
ADR-087 (the headless platform and driver rendering runs on), ADR-089 (the naming of rendered files), ADR-090 (the
lint and layout data behind the wireframe), ADR-110 (control sizes from the look, which only rendering knows),
ADR-081 (the accessibility model whose names and descriptions the language sets), ADR-133 (the US spelling of
`labeled_by`)

## Context

NewGUI builds user interfaces in C++. Windows are populated with `add_child()` and arranged with
`layout::builder`, the port of Haiku's `BLayoutBuilder` ([ADR-134](134-names-of-the-template.md)). This works, but
it mixes the structure of a window with its behavior, it gives tools nothing to work with (no preview, no formatter,
no string extraction beyond what `xgettext` sees in C++), and every change to a dialog is a C++ change.

The goal is a textual description of a user interface that humans read easily and that a compiler turns into C++
code for NewGUI. A survey of existing user interface description languages found three families:

- **XML vocabularies:** Qt Designer `.ui` (compiled by `uic`), XAML, GtkBuilder XML, LVGL XML, UIML.
- **Dedicated languages:** QML (compiled by `qmltc`), Slint, Blueprint (compiled to GtkBuilder XML).
- **Generic data languages:** KDL, YAML, JSON, TOML.

None of them models what NewGUI actually is. The requirements follow from the existing decisions:

- **Layout:** Haiku's group and grid layouts with spacing and insets that stay symbolic until the current look
  resolves them ([ADR-062](062-layout-engine.md)). A description that stores pixel values defeats look changes.
- **Actions:** Controls send messages identified by a 32-bit what code ([ADR-021](021-message-format.md)). There are
  no signals, slots or callbacks to bind to.
- **Names:** Views carry a `Name` property for scripting ([ADR-082](082-scripting.md)). Generated user interfaces must
  be scriptable and testable with `ngui-hey` like hand-written ones.
- **Translations:** Strings go through the `LIBNGUI_TRANSLATE` macros and gettext `.mo` catalogs, with a per-file
  `translation_context` ([ADR-049](049-translations.md)).
- **Looks:** Looks are interchangeable, so a description must not carry colors or styles, only references to
  `look::ColorRole` values.
- **Names in code:** PascalCase types without prefix, `lower_case` functions and constants (ADR-134).
- **Ownership:** Views pass to the view tree as `std::unique_ptr` ([ADR-015](015-api-style.md)); there are no global
  objects ([ADR-016](016-no-global-objects.md)).
- **License:** Everything that ships with NewGUI must be MIT-compatible, and the compiler's output must not put
  obligations on applications.

Adopting an existing language would import foreign semantics (signals and slots, reactive bindings, CSS box model,
styles and templates) that NewGUI has no counterpart for, or a license that restricts tooling (see Considered options).

## Decision

NewGUI gets its own declarative language for user interfaces. Its files use the extension `.ngui` and are compiled
ahead of time to C++23 by a command-line compiler, `ngui_uic`. There is no runtime interpreter in this decision.

- **Syntax family:** braces and `property: value;` statements, modeled on Blueprint: a type name, an optional
  instance name, and a block with properties, layout properties and children. This family is proven for widget trees
  (Blueprint, Slint, QML) and reads like the C++ it produces (`TextField find_edit` becomes a member `find_edit`).
- **Vocabulary:** Type names are the NewGUI names of ADR-134 where a class exists (`Window`, `Label`, `TextField`,
  `Button`, `GroupBox`, `Separator`). Layout containers (`VGroup`, `HGroup`, `Grid`) and layout items (`Glue`,
  `Strut`) are language vocabulary that map to the layouts of ADR-062. Property names are the setter names without
  `set_` (`set_view_color()` becomes `view_color`). Where a property has no such setter, it is named after the
  constructor parameter or the function it stands for. A schema file defines the complete mapping (see Schema).
- **No expressions in version 1:** no bindings, no arithmetic, no conditionals. Values are literals, symbols,
  references to named views and translated strings. The syntax reserves keywords for later extensions.
- **Versioned:** Every file starts with `using ngui 1;`. The language version is independent of the library version.

### Example

```text
//! Copyright 2026, Example Authors.
//! SPDX-License-Identifier: MIT

// find_dialog.ngui: ordinary comments like this one stay in this file.
using ngui 1;

namespace myapp::ui;
translation_context "FindDialog";

/// The dialog behind Edit > Find.
component FindDialog : Window {
  title: _("Find");
  default_button: ok_button;

  VGroup {
    insets: window;

    Grid {
      Label find_label {
        text: _("Find what:");
        layout { row: 0; column: 0; }
      }
      /// The text to search for.
      TextField find_edit {
        labeled_by: find_label;
        layout { row: 0; column: 1; }
      }
      CheckBox case_check {
        // TRANSLATORS: option in the find dialog
        label: C_("find dialog", "Match case");
        layout { row: 1; column: 0; column_span: 2; }
      }
    }

    Glue {}

    HGroup {
      Glue {}
      Button {
        label: _("Cancel");
        message: 'CNCL';
      }
      Button ok_button {
        label: _("Find");
        message: 'FIND';
      }
    }
  }
}
```

### Grammar

The grammar is normative. It uses the W3C EBNF notation of the XML specification: `::=` defines a rule, `|`
separates alternatives, `?`, `*` and `+` mean optional, zero or more and one or more, quoted text is a terminal,
`[...]` is a character class and `-` is set difference.

Lexical grammar. Files are UTF-8. Tokenization takes the longest match; a keyword wins over an identifier of the same
length, so `C_` and `::` are one token each and `8px` is a `Dimension`. Whitespace, line comments and block comments
separate tokens and are otherwise ignored by the parser, but kept in the lossless syntax tree. Documentation comments
and file comments are tokens of the syntactic grammar (see Comments). A reserved word cannot be used as an
identifier.

```ebnf
Whitespace     ::= ( ' ' | '\t' | '\r' | '\n' )+
LineComment    ::= '//' ( [^/!\n] [^\n]* | '//' [^\n]* )?     /* ignored, also with four or more slashes */
DocComment     ::= '///' ( [^/\n] [^\n]* )?                    /* documents the next declaration */
FileComment    ::= '//!' [^\n]*                                /* copied into the generated files */
BlockComment   ::= '/*' ( [^*] | '*'+ [^*/] )* '*'+ '/'      /* does not nest */

Keyword        ::= 'using' | 'component' | 'layout' | 'namespace' | 'translation_context' | 'true' | 'false'
                 | '_' | 'C_'
Reserved       ::= 'import' | 'export' | 'property' | 'bind' | 'on' | 'signal' | 'if' | 'for' | 'template'
                 | 'in' | 'out' | 'self' | 'parent' | 'null'

Ident          ::= [a-z_] [a-z0-9_]* - ( Keyword | Reserved )       /* snake_case: properties, names, symbols */
TypeIdent      ::= [A-Z] [A-Za-z0-9]*                               /* PascalCase: types and components */

String         ::= '"' ( [^"\\#x0A] | Escape )* '"'
Escape         ::= '\\' ( '"' | '\\' | 'n' | 't' | 'u{' [0-9A-Fa-f]+ '}' )
Integer        ::= '-'? ( '0' | [1-9] [0-9]* )
Float          ::= '-'? ( '0' | [1-9] [0-9]* ) '.' [0-9]+
Dimension      ::= ( Integer | Float ) Unit                         /* no whitespace before the unit */
Unit           ::= 'px'
FourCC         ::= "'" FourCCChar FourCCChar FourCCChar FourCCChar "'"
FourCCChar     ::= [#x20-#x7E] - ( "'" | '\\' )
```

Syntactic grammar:

```ebnf
Document       ::= FileComment* UsingDecl+ FileOption* Component+
UsingDecl      ::= 'using' Ident Integer ';'
FileOption     ::= 'namespace' QualifiedName ';'
                 | 'translation_context' String ';'
QualifiedName  ::= NamePart ( '::' NamePart )*                  /* no leading '::' */
NamePart       ::= Ident | TypeIdent

Component      ::= DocComment* 'component' TypeIdent ':' TypeIdent Body
Object         ::= DocComment* TypeIdent Ident? Body
Body           ::= '{' Member* '}'
Member         ::= Property | LayoutBlock | Object
Property       ::= Ident ':' Value ';'
LayoutBlock    ::= 'layout' '{' Property* '}'

Value          ::= Literal | Translated | Symbols | Call | Array
Literal        ::= String | Integer | Float | Dimension | FourCC | 'true' | 'false'
Translated     ::= '_' '(' String ')'
                 | 'C_' '(' String ',' String ')'
Symbols        ::= Ident ( '|' Ident )*
Call           ::= Ident '(' ( Value ( ',' Value )* ','? )? ')'
Array          ::= '[' ( Value ( ',' Value )* ','? )? ']'
```

Properties of the grammar:

- It is LALR(1); a transcription for a parser generator builds without conflicts and accepts the example above.
- A hand-written recursive-descent parser needs one token of lookahead everywhere but one place. A `Member` starts
  with `Ident`, `'layout'`, `DocComment` or `TypeIdent`, so the case of the first letter separates properties from
  objects. A `Value`
  that starts with `Ident` needs a second token: it is a `Call` if `'('` follows and `Symbols` otherwise (or the two
  rules are left-factored).
- Statements end with `;`. Line breaks carry no meaning, which keeps multi-line values unambiguous and lets the parser
  recover after an error at the next `;` or `}`.
- `Symbols` covers three cases that the parser cannot tell apart and the checker resolves by the property's type: an
  enumeration value (`insets: window`), a set of flags (`flags: not_zoomable | not_minimizable`) and a reference to a
  named view (`default_button: ok_button`).

### Semantics

The checker resolves a parsed document against a schema. The schema describes the vocabulary: types, their C++ class
and header, allowed children, properties with type and binding, layout properties per container, enumerations, flags,
message constants and color roles (see Schema). libngui provides and installs the schema for its own classes. An
application can add a schema for its own views and select it with an additional `using` declaration
(`using myapp 1;`).

- **S1 Usings:** The first declaration is `using ngui <major>;`. The compiler rejects unknown major versions. Further
  `using` declarations load additional schemas.
- **S2 File options:** Each file option appears at most once. `namespace` sets the C++ namespace of every component
  in the file, written as in C++ but without a leading `::` (`namespace myapp::ui;`). Each part must be a valid C++
  identifier and must not be a C++ keyword. Without the declaration, the namespace passed by the build applies (see
  Tooling). If both exist, the declaration in the file wins, because the file is where a reader of the generated
  names looks. If neither exists, compilation fails, so generated types never land in the global namespace.
  `translation_context` sets the translation context (see Translations). Namespace and context are independent:
  the namespace is a C++ scope, the context a key in the catalog.
- **S3 Components:** A component declares a C++ type whose root is an instance of the base type after the colon.
  Properties in the component body apply to that root. A file may contain several components. A component may use
  another component of the same file as a child type. Cycles are an error. The base may be any type that can hold
  the component's children, not only `Window`: the root of `component Content : VGroup` is a `layout::GroupView`.
  The root exists before `setup()` runs, so a property with a constructor binding (see Schema) is an error in the
  body of a component; the code that creates the root passes the argument. A component used as a child type needs a
  base without required constructor properties.
- **S4 Names:** An instance name must be unique within its component. Named instances become members of the generated
  type and get their `Name` property set to the instance name, so scripting (ADR-082) and `ngui-hey` address them
  without extra code. Unnamed instances are created and owned by the view tree but not exposed. Their `Name` is
  empty: the compiler invents none, so a name in a snapshot, a lint path or a script is always one from the file.
  `setup()` leaves the name of the root alone, which belongs to the code that created it.
  An instance name must not be a C++ keyword (`delete`, `default`) or the name of a function of the generated type
  (`setup`, `take_focus`); the checker reports it at the `.ngui` line, not the C++ compiler in generated code. The
  names of generated functions are refused in every component, also where the function is not generated, so that
  marking a view with `focus` never makes an existing name invalid. Two exceptions to the rule for `Name`:
  - A type that is no `Handler`, such as `MenuItem` or a column of a `ColumnListView`, has no `Name`. A named instance
    of it is a member of the generated type only.
  - The name of a `Menu` is also the label of the item that opens it. The menu gets the instance name as its `Name`,
    and its `label` goes to the item (`superitem()->set_label()`) once the menu is in its parent. An unnamed menu
    works the same way, with an empty `Name`.
- **S5 Types and properties:** Every property is checked against the schema for existence and type. Setting a property
  twice in the same block is an error. A type that accepts no children (for example `Button`) rejects objects in its
  body. The order of the properties in a block has no meaning (see Order of construction).
- **S6 Layout:** A `layout` block holds what the parent container knows about the child: `row`, `column`, `row_span`
  and `column_span` in a `Grid`, `weight` in a group or `SplitView`, `tab_label` in a `TabView`. A layout block under a
  parent that defines no layout properties is an error.
  - **Cells:** `row` and `column` are required in a `Grid`, and two children that share a cell are an error. libngui
    refuses the second child and destroys it, which would leave its member dangling.
  - **Groups are views:** A `VGroup`, `HGroup` or `Grid` is always a view (`layout::GroupView`, `layout::GridView`),
    at the root and inside, named or not. It never becomes a nested layout without a view, which
    `layout::builder` makes with `add_group(orientation)`. One rule keeps the tree of views the one the file shows,
    and giving a group a name does not change that tree. The price is one plain view per group.
  - **Tab labels:** `tab_label` is required for a page of a `TabView`. Without it libngui shows the name of the page,
    which is an identifier or empty.
  - **Label in a column of its own:** `label_column` puts the label of a `TextField`, `MenuField` or `Spinner` into
    that column and the field into `column`, so that labels line up:
    `layout { row: 0; label_column: 0; column: 1; }`. Both parts count as occupied cells.
  - **Struts:** `Strut { length: 6px; }` is a fixed space along a `VGroup` or `HGroup`; `length` also takes a spacing
    symbol. A `Strut` in a `Grid` is an error, because a grid has no direction.

  Spacing and insets are symbols (`insets: window`) that the compiler emits as the symbolic constants of
  ADR-062 (`layout::use_window_insets`, `layout::use_default_spacing` and so on). The compiler never turns them into
  pixel values. An explicit `Dimension` such as `8px` is allowed where the schema permits it and is emitted as is.
- **S7 Messages:** A `FourCC` literal is a 32-bit what code (ADR-021). A symbol in a message property refers to a
  message constant declared in a schema. Message fields and explicit targets are not part of version 1, so controls
  use their default target.
- **S8 Colors:** Color properties accept `ColorRole` symbols only. There are no color literals in version 1, because
  looks own the actual colors.
- **S9 Diagnostics:** Errors carry `file:line:column` and, for unknown names, suggestions from the schema ("`TextField`
  has no property `lable`; did you mean `label`?"). A reserved word used as a value names the symbol that was probably
  meant: the value of a control is `control_on`, not `on`.

### Schema

A property is rarely more than one setter with one argument, but not always, and not every child is added with
`add_child()`. The schema therefore names a binding for each property and for each pair of parent and child type:

| Binding | Generated code | Examples |
|---|---|---|
| `constructor` | An argument of the constructor | `vertical_scroll_bar` of a `ScrollView`, `border` of a `ColumnListView`, `trailing_label` of a `StatusBar` |
| `setter` | A member function of the object | `label`, `range`, `value` of a `StatusBar` (`set_to()`) |
| `layout_setter` | A member function of the view's layout | `insets` and `spacing` of a `VGroup`, `HGroup` or `Grid` |
| `child` | How the parent takes the child | `add_view()` of a layout, `add_item()` of a `Menu`, `add_tab()`, `add_column()`, the target of a `ScrollView` (`constructor`) |
| `child_property` | A property of the child that its parent holds | `weight`, `row`, `tab_label` (`Tab::set_label()`), `field` of a column |
| `final` | A call after the whole tree of the component is built | `selected_page` of a `TabView`, `default` of a `Button`, `default_button` of a `Window`, `focus` of a view |

- **Constructor arguments:** The schema marks which are required and gives the others their default. A missing
  required property is an error. Arguments that the language does not name, such as the flags of a `ScrollView`, have
  a value in the schema.
- **Several parameters:** An array fills the parameters of a function in order: `range: [16, 64];`,
  `limit_labels: [_("Small"), _("Large")];`. The schema lists the accepted counts, for `insets` one (all sides), two
  (horizontal, vertical) or four (left, top, right, bottom). Another count is an error.
- **Value types:** A call builds a value of a type that the schema declares. `size(230px, unset)` is a `gfx::Size`;
  `unset` and `unlimited` stand for `layout::size_unset` and `layout::size_unlimited`. A call that the schema does not
  declare is an error, so calls never become expressions.
- **Characters:** Where the schema declares a character, as for `shortcut` of a `MenuItem`, the value is a string of
  exactly one code point. A shortcut that needs more than Command takes an array: `shortcut: ["N", shift];`.
- **References instead of indexes:** `selected_page: appearance_page;` names a page of the `TabView`. The compiler
  works out the index, so that reordering the pages does not change the selection.
- **Default button:** `default: true;` on a `Button` works in every component. `default_button` stays for components
  whose base is `Window`. More than one default button in a component is an error.
- **First focus:** `focus: true;` marks the view that has the keyboard focus first. Every view has the property, at
  most one per component sets it, and that view must be named. Only a view in a window can take the focus:
  `View::make_focus()` does nothing without one, and a group component is usually built before it is put into a
  window. The generated type therefore gets a function `take_focus()` when a view is marked. For a `Window` component
  `setup()` calls it last; for any other component the application calls it once the root is in its window. A
  component used as a child type does not take the focus by itself. A marked view on a page of a `TabView`
  that is not the first or the `selected_page` is an error.
- **Columns and rows:** The columns of a `ColumnListView` are structure and may be children, each with the index of
  its field: `StringColumn { title: _("Kind"); width: 110px; layout { field: 3; } }`. Rows, list items and other data
  stay in C++.
- **Views that need application state:** Generated code passes no application objects, and there are no globals
  (ADR-016). A view from an application schema that needs one, such as a cache, takes it through a setter that the
  application calls on the named member after `setup()`. Until then the view must be valid without it; rendering for
  documentation never calls the setter.
- **File format:** Schema files use the tokens and the block syntax of this language, so `libngui_dsl` needs no second
  parser and no library for a data format. Their grammar is defined with the implementation.

### Order of construction

The order in which generated code makes its calls is fixed by the schema, never by the order of properties in the
file. libngui depends on it: `set_value()` clamps to the range, and a new `Spinner` has the range 0 to 0, so `value: 3;`
written before `range: [0, 20];` would otherwise silently become 0. For each object, `setup()`:

1. builds the children that the object's constructor takes, such as the target of a `ScrollView`,
2. creates the object with its constructor properties and stores the member if it is named,
3. calls the setters in the order the schema lists them, with ranges before values,
4. builds the other children in the order of the file and adds each with its `child` binding and child properties,
5. hands the object to its parent.

After the last object it makes the `final` calls: first the selected pages, then the default button, each in the order
of the file, and for a `Window` component `take_focus()` at the end. `Window::set_default_button()` shows why
they come last: it asserts that the button is already in the window, while the example above names the button before
the children. `default: true;` has no such condition: `Button::make_default()` keeps the mark, and the button becomes
the window's default button when it is attached.

For a root that exists already, steps 1 and 2 do not apply. For a `VGroup` or `HGroup` component, `setup()` also sets
the orientation of the root's layout, so any `GroupView` can be passed.

### Translations

- `_("text")` marks a translatable string in the file's context. `C_("context", "text")` sets an explicit context.
- `translation_context "Name";` sets the context for the file. Without it, the context is the file stem
  (`find_dialog`). The generated source file declares the context constant that ADR-049 requires inside the file's
  namespace, so the macros in `setup()` find it.
- A comment that starts with `TRANSLATORS:` directly above the property is the translator comment of that string.
- The generated code uses the macros of `<libngui/locale/catalog.hpp>`: `LIBNGUI_TRANSLATE` for `_()`,
  `LIBNGUI_TRANSLATE_CONTEXT` for `C_()`, `LIBNGUI_TRANSLATE_COMMENT` when a translator comment is present and
  `LIBNGUI_TRANSLATE_ALL` for context and comment together. Catalogs are the `.mo` files of ADR-049.
- `xgettext` does not understand `.ngui` files. `ngui_uic extract` writes a `.pot` file instead, including contexts,
  source references and translator comments.

### Accessibility

- **Properties of every view:** The schema gives every view three properties of `View`
  ([ADR-081](081-accessibility.md)): `accessible_name` (`set_accessible_name()`), `accessible_description`
  (`set_accessible_description()`) and `live_region` (`set_live_region()`, with the symbols `off`, `polite` and
  `assertive`). They belong to the base vocabulary, so they also exist on views that applications add through their
  own schemas. Names and descriptions take translated strings like any other text.
- **`labeled_by`:** A view names the label beside it with `labeled_by: find_label;`. The reference must be a named
  instance of the same component whose type the schema marks as a label (`Label`). The compiler sets the view's
  accessible name to the label's text with the same translated string, so a screen reader announces what is
  visible and both stay one catalog entry. The text is copied as written, punctuation included. `labeled_by` and
  `accessible_name` on the same view are an error. `labeled_by` is a property of the language, not a setter, so no
  schema may define a property of that name.
- **No relation in libngui:** libngui has no relation between a view and its label, so the copy happens in
  `setup()`. If libngui gains such a relation, the generated code can use it without a change to `.ngui` files.
- **Compile-time check:** The schema marks the controls that need a name for assistive technology, the same set that
  `test::lint()` checks with `LintCheck::unnamed` (buttons, check boxes, sliders, text fields, menu fields and
  lists), and the property that serves as their visible label, for example `label` of a `Button`. A control with
  neither that property, `accessible_name` nor `labeled_by` gets a warning with file and line: the finding that
  the lint would report only after rendering. Like the lint finding it is a warning, not an error (ADR-081), and
  `--no-warn unnamed` turns it off for one invocation.
- **Spelling:** The property is `labeled_by` in US English, as [ADR-133](133-documents-in-us-english.md) requires.
  ARIA's `aria-labelledby` uses the British spelling, which `codespell` with the repository's `en-GB_to_en-US`
  dictionary flags in prose, so documentation of the language would otherwise fight the spell check.
- **Tests:** Generated user interfaces can be checked with the accessibility snapshots of the test kit (ADR-081),
  like hand-written ones.

### Comments

- `//` line comments and `/* */` block comments are for readers of the `.ngui` file. They never reach the generated
  code; the formatter keeps them. `////` (four or more slashes) and `/** */` are ordinary comments too.
- `//!` lines before the first `using` are file comments. They are copied in order, as `//` comments, directly
  below the banner of the generated header and source file. Typical content is copyright and SPDX lines.
- `///` lines directly before a `component` or a named object are documentation comments. They become `///`
  Doxygen comments on the generated type or member, so the documentation appears in the API reference and in
  editors. Doxygen commands such as `@brief` or `\see` pass through unchanged.
- A documentation comment before an unnamed object is an error, because nothing is declared for it. In any other
  position `///` and `//!` are syntax errors, so a misplaced comment cannot vanish silently.
- The text after the marker is copied verbatim, minus one leading space. A line that ends in a backslash is an
  error, because in C++ it would continue the comment onto the next generated line.
- Apart from file comments, the generated source file carries no comments from the `.ngui` file. `setup()` is not
  meant to be read; what a reader needs belongs to the declarations in the header.
- Translator comments remain ordinary `//` comments that start with `TRANSLATORS:` (see Translations).

### Generated code

- One `.ngui` file produces one header, one source file and one dependency file. Generated files start with a
  "generated by ngui_uic, do not edit" banner.
- **Location:** Output goes to `ngui_uic/<target>/` in the binary directory of the target, never into the source
  tree. The path of the `.ngui` file relative to the current source directory is kept, so `dialogs/find.ngui`
  becomes `dialogs/find.ngui.hpp` and `dialogs/find.ngui.cpp`, and two files with the same name in different
  directories do not collide. The directory is a private include directory of the target, so application code
  writes `#include "dialogs/find.ngui.hpp"`.
- **Dependencies:** A `.ngui` file depends on more than itself: every `using` loads a schema. `compile` therefore
  writes a dependency file in Makefile syntax that lists the `.ngui` file and every schema file it loaded.
  `ngui_add_ui()` passes it to `add_custom_command(DEPFILE)`, so a change to an application's schema regenerates
  the user interfaces that use it. Without the dependency file the build would keep stale generated code.
- **Failure and rebuilds:** A failed compile writes nothing. Outputs are replaced atomically and only when their
  content changes, so regenerating an unchanged user interface does not recompile the C++ that includes it.
- **Line directives:** With the option `--line-directives`, the statements in `setup()` carry `#line` directives
  that point to the `.ngui` file, so compiler messages about generated code and a debugger stepping through
  `setup()` show the `.ngui` line. The option is off by default: when the fault lies in `ngui_uic` itself, a
  message would point to a `.ngui` line that is correct. The header never carries line directives, so the
  declarations that application code uses always read as C++.
- Each component produces a plain type in the namespace of S2. It holds one member per named instance and a
  `setup()` function that builds the view tree into an existing root object that the application constructs and owns:
  `setup(ngui::Window&)` for a `Window` component, `setup(ngui::layout::GroupView&)` for a `VGroup` or `HGroup`
  component. The application keeps its own `Window` subclass for message handling. The
  generated type never depends on application code.
- `setup()` creates each view as a `std::unique_ptr` and hands it to the view tree (ADR-015). Members are non-owning
  pointers into that tree, valid as long as the root object lives.
- Generated code follows `CONVENTION.md` like hand-written code: no global objects (ADR-016), names per ADR-134. All
  checks happen at compile time; `setup()` contains no validation logic.
- Output is deterministic: the same input, schema and compiler version produce byte-identical files.
- **Templates and output model:** Code generation has two layers. `qmltc` works the same way: it builds an output
  model (`QmltcOutputIR`) and writes it with a code writer (`QmltcCodeWriter`).
  - The generator turns the checked syntax tree into a model of the output, and every decision is made there: the
    order of includes and members, escaped string literals and comments (including the backslash rule of
    Comments), the choice of the translation macro and the line directives. The model uses ordered containers,
    which keeps the output deterministic.
  - Each output file (header, source, render source and the `.pot` template) is rendered from a text template that
    holds the banner, the slots for file comments, the includes, the namespace and the skeleton of the type.
  - The templates are logic-less: a subset of Mustache with variables, sections over lists, inverted sections,
    partials and comments, and without escaping. Mustache escapes variables for HTML by default, which would
    break `#include <...>` and `&&`; all escaping for C++ happens in the model before data reaches a template.
    Engines in the style of Jinja, such as inja, were not chosen: loops and conditions in templates move
    decisions out of typed, tested code, and inja would bring nlohmann/json as a dependency.
  - The statements of `setup()` follow the nesting of the views, which templates indent badly. A code writer
    renders each statement from a partial template (creating a view, setting a property, adding a child) and
    adds only indentation and order. The finished block goes into the source template unchanged.
  - `libngui_dsl` implements the template subset itself and needs no template library.
  - The templates are files in `libngui_dsl/templates/`, embedded into `ngui_uic` at build time, so the compiler
    reads no files at run time other than its inputs and schemas.
  - Users cannot replace templates in version 1. The data model of the templates would become public API while
    the vocabulary still changes in 0.x (ADR-142), and NewGUI could no longer test that the generated code
    compiles.
  - Each template has a golden-file test of its output; the conformance test in libngui compiles the result.

Illustrative header for the example (the C++ API names are subject to the schema):

```cpp
// find_dialog.ngui.hpp - generated by ngui_uic, do not edit
// Copyright 2026, Example Authors.
// SPDX-License-Identifier: MIT
#pragma once

#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

namespace myapp::ui {

/// The dialog behind Edit > Find.
struct FindDialog {
    ngui::widgets::Label* find_label = nullptr;
    /// The text to search for.
    ngui::widgets::TextField* find_edit = nullptr;
    ngui::widgets::CheckBox* case_check = nullptr;
    ngui::widgets::Button* ok_button = nullptr;

    void setup(ngui::Window& window);
};

} // namespace myapp::ui
```

### Tooling

`ngui_uic` is one executable with subcommands:

- `compile`: `.ngui` to header, source and dependency file, used by the build.
- `check`: parse and check without output, for editors and CI.
- `format`: rewrite a file in the canonical format. The canonical format is part of the language; files in the
  repository are formatted.
- `extract`: write the `.pot` catalog template.
- `render-source`: write the source of the program that renders documentation images (see Rendering for
  documentation).

The parser builds a lossless syntax tree that keeps comments and whitespace, so `format` and later tools such as a
visual editor can write files back without losing content. The parser gets a fuzz target.

CMake integration is a function exported with the package,
`ngui_add_ui(<target> FILES <file>... [NAMESPACE <ns>] [LINE_DIRECTIVES])`. It runs the compiler on the build host,
passes the dependency file to CMake and adds the generated sources and their include directory to the target.
`LINE_DIRECTIVES` switches on `--line-directives`, for example only in debug configurations. `NAMESPACE` is the
default for files without a `namespace` declaration and may be omitted when every file declares its own. When
cross-compiling, the build uses a host build of `ngui_uic`.

### Rendering for documentation

Components can be rendered as SVG images for documentation and review. One run produces two kinds of image:

- **Appearance:** the window as its look draws it. `Window::record()` returns the display list after pending layout
  and drawing, and `gfx::export_svg()` writes it ([ADR-085](085-svg-export.md)). Text is written as glyph outlines by
  default, so the image looks the same everywhere; `TEXT_MODE text` writes searchable `<text>` elements instead.
- **Wireframe:** the real geometry without the look's drawing. Every view is a box at the frame the layout gave it,
  labeled with its class and, if it has one, its instance name; containers are dashed. The findings of `test::lint()`
  ([ADR-090](090-snapshot-api.md)) are marked in the image: truncated text, overlapping siblings, views below their
  minimum size and views beyond their parent. Frames and findings come from the real layout and the text system, so
  the proportions and the truncation in a wireframe are those of the configuration it was rendered in.

Neither image can be drawn from the syntax tree alone. Text widths, control sizes from the look
([ADR-110](110-sizes-and-parts-from-the-look.md)) and spacing resolved through the look and the text system (ADR-062)
decide proportions and truncation, and none of them is known before the views exist. An approximation in `ngui_uic`
would be a second layout engine that errs exactly where truncation happens. A structure diagram drawn from the syntax
tree is possible, but it must not be presented as a wireframe; it is not part of this decision.

**Division of work:** Rendering needs libngui, and `libngui_dsl` must not depend on it (see Placement).

- `ngui_uic render-source` generates one render source per `.ngui` file: a translation unit that uses libngui's API
  like any other generated code. Generating it needs no libngui.
- `ngui_add_ui_docs(<target> FILES <file>... OUTPUT_DIRECTORY <dir> [CONFIGURATIONS <name>...]
  [SIZES preferred minimum] [TEXT_MODE paths|text] [LINK_LIBRARIES <library>...] [ALLOW_LINT_ERRORS])`, exported
  with libngui's package, builds these sources together with the target's generated code into a program, links it
  to the test kit (`ngui::testkit`, [ADR-087](087-test-kit.md), built with `LIBNGUI_BUILD_TESTKIT`) and runs it as
  the target `<target>_ui_docs`. The program is an ordinary build target: it stays in the build directory and is
  rebuilt incrementally. It contains no application code and is never installed.
- **Application views come from a library:** A component that uses views from an application schema
  (`using myapp 1;`) needs their implementation in the render program. An executable cannot be linked into another
  program, so such views must live in a library target, given as `LINK_LIBRARIES`. If `<target>` is itself a
  library, it is linked without being named. `ngui_add_ui_docs()` rejects an executable in `LINK_LIBRARIES` at
  configure time. A view whose implementation is missing makes the render program fail to link; there is no
  placeholder, because a box of guessed size would show exactly the proportions and truncation that rendering
  exists to check. Placeholders are left to a structure diagram, which this ADR does not decide.
- The target is not part of `all`. It runs a program on the build host, so when cross-compiling it works only through
  `CMAKE_CROSSCOMPILING_EMULATOR`.

**The run:**

- The program runs on the headless platform through `test::Driver`, chosen by name as ADR-087 requires, with the
  settings of the test environment: a manual clock, English and the light scheme unless a configuration says
  otherwise.
- For each component it constructs the root. A `Window` component renders its own window; any other component is
  placed into a host window with window insets. It then calls `setup()` and waits for idle.
- The window gets the component's preferred size. With `SIZES minimum` it is also rendered at its minimum size: the
  worst case for truncation that a user reaches by resizing.
- Configurations are those of the lint matrix (`test::LintConfiguration`: scale, pseudo-localization, text system and
  look). The default is one configuration, the current look at 1x. `CONFIGURATIONS default` uses
  `test::default_lint_matrix()`: 1x, 1.5x, 2x and pseudo-localized.
- Files follow the naming of snapshot references ([ADR-089](089-snapshot-references.md)):
  `<Component>.<appearance|wireframe>.<configuration>.<size>.svg`, and the findings of each run as
  `<Component>.<configuration>.<size>.lint.txt` (`LintReport::text()`).
- Lint errors fail the target unless `ALLOW_LINT_ERRORS` is given. Warnings are written but do not fail it.
- Both images are deterministic: the same inputs give byte-identical files (ADR-085, rule E1; bundled fonts,
  ADR-044). They can be reviewed like snapshot references.

**What the test kit lacks today:**

- `test::layout_text()` returns text for snapshots, with frames relative to the parent. The wireframe needs the same
  data structured: the view tree with class, name, absolute frame, hidden state and whether a view is a container,
  with paths in the form of `LintFinding::path` (`"box/ok"`) so findings can be placed. Parsing the snapshot text
  would tie the wireframe to a format written for humans.
- `test::LintConfiguration` has no color scheme. Rendering the dark scheme needs one, as snapshot references already
  have one directory per scheme (ADR-089).

### Placement

The language lives in a nested workspace `workspaces/ngui_dsl/` with two packages, following the nested-workspace
rules of cmake-canonical:

- `libngui_dsl`: lexer, parser, syntax tree, schema loader, checker, formatter, code generator and its templates.
  It does not depend on libngui; the schema is input data.
- `ngui_uic`: the command-line front end.

Because packages in a nested workspace may only depend on their own workspace, tests that compile generated code
against libngui live outside the workspace: libngui gets a schema conformance test (one generated file per type,
using every property), and `ngui_demo` uses `ngui_add_ui()` for at least one window. `libngui_dsl` tests itself with
a test schema.

The acceptance test is a real window: the gallery's window exists in C++ and as a `.ngui` file. The tree that the
generated code builds and the tree built by hand must give the same `test::layout_text()`. That text holds the class,
name and frame of every view, so the comparison also covers S4 for unnamed views and the rule of S6 that groups are
views.

### License of the output

- The compiler is MIT like the rest of NewGUI.
- The text that `ngui_uic` emits comes from the template files in `libngui_dsl/templates/` (see Generated code).
  Each template starts with a Mustache comment that holds its copyright line and
  `SPDX-License-Identifier: MIT-0`. A comment is not rendered, so the tag stays in the template and never reaches
  a generated file. License tools such as REUSE read the tag per file, which makes the boundary between the MIT
  compiler and the MIT-0 text it emits exact.
- No emitted text is a literal in the compiler's C++ code: the code writer for `setup()` renders partial templates
  and adds only indentation and order. Text that a generated file needs is added as a template or a partial,
  never as a string in the generator.
- Generated files therefore carry no license obligation from NewGUI, and applications may use them under any
  terms. The rest of a generated file is the application's own material: names, strings and comments from its
  `.ngui` file. File comments let a project put its own copyright and SPDX lines into the generated files, so
  license tools see the same terms as for the `.ngui` source.

## Consequences

**Positive:**

- Window structure becomes declarative and reviewable without reading C++. Translators see real contexts and
  comments.
- The vocabulary matches NewGUI exactly: symbolic spacing, messages, names, color roles. No foreign semantics have to
  be emulated.
- Errors in user interfaces are found at build time with precise diagnostics instead of at run time.
- Missing names for assistive technology are reported at compile time with file and line, and a visible label
  becomes the accessible name of its field without a second string.
- Documentation images and wireframes come from the same description and the same layout as the application.
  Truncation at another scale, at minimum size or with longer translations shows up before a release.
- Generated types and members carry the documentation written in the `.ngui` file, so they appear in the API
  reference and in editors like hand-written code.
- The lossless syntax tree and the canonical format prepare a preview, a language server and a visual editor without
  committing to them now.
- Everything stays MIT, and applications get output without obligations.

**Negative:**

- NewGUI has to maintain a language: grammar, checker, code generator, formatter and documentation. That is a
  permanent cost, not a one-off.
- The schema is more than a list of names: it holds bindings, required arguments and the order of calls. Writing it
  takes knowledge of each class that the headers do not state, such as ranges before values.
- Properties with a constructor binding cannot be set on the root of a component. The alternative, a generated
  `create()` beside `setup()`, would add API for a rare case.
- The schema is a second description of the API. It can drift from the C++ headers; only the conformance test keeps
  them in line.
- During 0.x the vocabulary changes with every minor version (ADR-142). `.ngui` files break when the library breaks,
  even though the grammar stays stable.
- No existing editor, highlighter or visual designer knows the language at first.
- Without expressions, anything dynamic stays in C++. Some dialogs will be split between a `.ngui` file and code.
- Applications that use their own views in `.ngui` files and want rendered documentation must put those views into
  a library target.
- `labeled_by` copies the label's text in `setup()`. When application code later changes the label's text, the
  accessible name does not follow until libngui has a relation between a view and its label.
- Rendering needs the test kit and a program that runs on the build host. It is a separate target and does not run
  when cross-compiling without an emulator.
- The test kit needs a structured layout tree and a color scheme in its lint configurations before wireframes and
  dark renderings work.

**Neutral:**

- Documentation comments are copied verbatim; `ngui_uic` does not check their Doxygen syntax.
- `layout::builder` remains the C++ API and the target of the generated code. Hand-written user interfaces stay
  possible and supported.
- The language version (`using ngui 1;`) and the library version evolve independently.

## Considered options

Licenses were checked on 2026-12-18.

| Option | License of format or tooling | Reason against |
|---|---|---|
| Qt Designer `.ui` and `uic` | `uic`: commercial or GPL-3.0-only with Qt GPL Exception 1.0, which frees the output | Qt semantics: signals and slots, size policies, pixel spacing. Remains a candidate for a later importer, not as the primary format. |
| QML with `qmltc` | Qt licensing as above | Output is bound to Qt's meta-object system; reactive bindings and JavaScript expressions. |
| Slint | Framework and language tooling GPL-3.0-only, Slint Royalty-free 2.0 or commercial; documentation MIT | Reactive property system with no counterpart in NewGUI; compiler not reusable under MIT. A model for architecture, not a format to adopt. |
| GtkBuilder XML and Blueprint | `blueprint-compiler`: LGPL-3.0-or-later, written in Python | GObject property and signal model; Python tool dependency. Blueprint is the syntax model for this ADR. |
| XAML syntax with an own vocabulary | [MS-XAML] under the Open Specification Promise (patent non-assertion by Microsoft, no protection against third-party patents) | Feasible, because the object mapping defines no vocabulary. Verbose, and users expect WPF semantics (bindings, styles, templates). |
| LVGL XML | Own format license (version 1.0, June 2025) that forbids releasing code generators or tools that read or interpret the format | Excluded by its license. |
| KDL | Generic language; `ckdl` parser in C11 with C++20 bindings, MIT | Works structurally, but diagnostics stay generic, translations need type annotations and what codes have no literal. Good for prototyping semantics, weak as a long-lived format. |
| YAML, JSON, TOML | Various permissive | YAML: significant whitespace and implicit typing; JSON: no comments, heavy quoting; TOML: unsuited to deep trees. |
| UIML 4.0 | OASIS standard of 2009, freely implementable | Abstract multi-platform model, technical committee closed, no ecosystem. |
| No language, `layout::builder` only | n/a | Zero cost, but no tooling, no extraction beyond C++ and no path to a preview or editor. |

## What this ADR does not decide

- Bindings, expressions, conditionals and component parameters. The keywords are reserved.
- Loading `.ngui` files at run time, a live preview and a visual editor.
- An importer for Qt Designer `.ui` files.
- A language server and editor plugins.
- Message fields and explicit message targets.
- Plural forms in translated strings.
- Embedding resources such as images and fonts in generated code. Views refer to resources through the existing
  mechanisms: bundled and system fonts ([ADR-044](044-font-sources.md)), fonts by path or bytes
  ([ADR-048](048-font-loading.md)) and icons as SVG ([ADR-068](068-icons-as-svg.md)).
- Where rendered images live: checked in next to the documentation, or produced by the docs workflow.
- Sample content for rendering, such as texts in fields or entries in lists. Empty views render empty; a block of
  sample values in the language would be an extension of the grammar.
- A structure diagram drawn from the syntax tree.
- The grammar of schema files.
- Color literals, such as the sample color of a `ColorWell`. S8 stands; application code sets such colors.

## Implementation status

Proposed. Nothing is implemented. Prerequisites:

1. The nested-workspace rules of cmake-canonical are available to NewGUI.
2. Layout-dependent tooling in NewGUI (CI matrix, tidy and similar scripts) uses marker-based discovery.
3. NewGUI's presets are split into a shared policy file and project presets.
4. `workspaces/ngui_dsl/` exists before any code lands in it, so that its history stays extractable.

## Notes

- The C++ names in this ADR were checked against `docs/naming/api-names.json` at commit `4fecb2d`:
  `ngui::Window` (`set_default_button`), `widgets::Label`, `widgets::TextField`, `widgets::CheckBox`,
  `widgets::Button`, `Invoker::set_message`, `Handler::set_name`, `View::set_view_color`, `look::ColorRole`,
  `layout::builder`, the `layout::use_*` spacing constants and the `LIBNGUI_TRANSLATE*` macros. The DSL names
  `VGroup`, `HGroup`, `Grid` and `Glue` are vocabulary of the language, not C++ classes.
- The rendering section was checked against the headers at the same commit: `Window::record()` (`window.hpp`),
  `gfx::export_svg()`, and in `libngui/test/lint.hpp` `test::lint()`, `test::layout_text()`,
  `test::lint_matrix()`, `test::default_lint_matrix()`, `test::LintConfiguration` and `LintFinding::path`; the test
  kit is built with the CMake option `LIBNGUI_BUILD_TESTKIT`.
- The accessibility section was checked against `libngui/view.hpp` and `libngui/accessibility/accessibility.hpp`:
  `View::set_accessible_name()` (documented for "a text field with a label beside it"),
  `View::set_accessible_description()`, `View::set_live_region()` with `accessibility::AccessibleLive` (`off`,
  `polite`, `assertive`) and `test::LintCheck::unnamed`. Neither header has a relation between a view and its label.
- The sections Schema and Order of construction answer the findings from describing the gallery's window in this
  language. They were checked against the headers and sources at commit `73b004a`; a hand-written `setup()` with the
  calls of the table passes the syntax check of GCC 13. It was not linked or run.
- The grammar check is reproducible: [`assets/146/ngui.lark`](assets/146/ngui.lark) transcribes the EBNF for the
  `lark` parser generator, and `python3 docs/adr/assets/146/check_grammar.py docs/adr/146-ui-description-language.md`
  builds an LALR(1) parser, parses the example of this ADR and runs positive and negative cases (requires `lark`).
- Open questions for implementation: the default target of controls created by `setup()`, and how much of the
  schema can be generated from the headers (`.github/scripts/api-names.py`, removed since, read the installed headers
  through clang's syntax tree; ADR-134 names its last commit). Bindings and the order of calls have to be written by hand.
- References:
  - Qt Designer UI file format: <https://doc.qt.io/qt-6/designer-ui-file-format.html>
  - Qt GPL Exception 1.0: <https://doc.qt.io/qt-6/qt-gpl-exception-1-0.html>
  - Slint license: <https://raw.githubusercontent.com/slint-ui/slint/HEAD/LICENSE.md>
  - Slint translations: <https://docs.slint.dev/latest/docs/slint/guide/development/translations/>
  - XAML vocabularies and [MS-XAML]: <https://learn.microsoft.com/en-us/openspecs/microsoft_domain_specific_languages/ms-wpfxv-2012/bf28cd01-484a-428a-8526-4111df33f4f2>
  - LVGL XML license: <https://docs.lvgl.io/9.3/details/auxiliary-modules/xml/license.html>
  - KDL: <https://github.com/kdl-org/kdl>, ckdl: <https://github.com/tjol/ckdl>
  - qmltc code writer: <https://code.qt.io/cgit/qt/qtdeclarative.git/tree/tools/qmltc/qmltccodewriter.h>
  - Mustache manual (logic-less templates, escaping): <https://manpages.ubuntu.com/manpages/noble/man5/mustache.5.html>

## History

- 2026-12-19: renumbered from ADR-144 to ADR-146. Both this ADR and the layout check (PR #454) were merged as
  ADR-144, and the layout check came first; its number stays.
- 2026-12-22: added Schema and Order of construction, made S3, S4 and S6 precise, after the gallery's window was
  described in the language. The grammar did not change.
- 2026-12-23: settled what the comparison of the gallery's two trees left open: the first focus (`focus`,
  `take_focus()`), the empty name of unnamed instances (S4) and groups as views (S6). Tab labels became required, and
  S4 refuses instance names that generated C++ cannot use.
