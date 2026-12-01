# ADR-070: File-type icons without a type database

**Status:** Accepted  
**Date:** 2026-11-28  
**Deciders:** Maintainer  
**Related:** ADR-068 (icons as SVG), ADR-076 (the native file dialogs that made the original plan impossible),
ADR-066 (a list an application can show the icons in)

## Context

Haiku knows the type of every file as a MIME type, keeps a system-wide, installable and observable MIME database
(with icons as HVIF data, preferred applications and attributes), and determines a file's type from its
attributes or by examining its content. Tracker shows each file with the icon of its type.

The plan was to show such icons in `BFilePanel`. "Geplant waren Icons im `BFilePanel`, aber der zeigt den nativen
Dateidialog des Systems, in den NewGUI nichts zeichnen kann." (PR #152)

## Decision

File-type icons come **as an API**, with Haiku's MIME database **compiled in** as a fixed table and types guessed
from the file name only.

- `BMimeType` (`<ngui/MimeType.h>`) to the extent needed: Haiku's validity rules (1 to 239 characters, no
  separators, at most one `/`), supertypes, case-insensitive equality, and from the database `IsInstalled()`,
  `ShortDescription()`, `FileExtensions()`, `GetIcon()`. `GuessMimeType(name)` takes the text after the last dot,
  otherwise `application/octet-stream`.
- `src/MimeTable.cpp` is Haiku's `src/data/mime_db` (commit `b1d497bb69`, 177 types), generated reproducibly by
  `tools/mime/generate-mime-table.py`.
- The icons in Haiku's database are HVIF, the SVGs come from Icon-O-Matic sources, so bytes cannot be compared.
  The 74 types with an icon were mapped by comparing colours and path coordinates (the name decided ties); the
  mapping is a checked list in the script, which aborts if database and list diverge.
- `BIconUtils::GetTypeIcon(type)` takes the type's icon, else its supertype's, as Haiku's
  `BNodeInfo::GetTrackerIcon()` without preferred applications. `BIconUtils::GetFileIcon(path)` returns what Tracker
  shows: folder, volume for a file-system root, a link's target (or its own icon if dangling), the application
  icon for executables of unknown type, else the type's icon.

## Consequences

**Positive:**

- Applications can show their own file lists with Haiku's icons, for example in a `BColumnListView`.
- No system database to install or keep in sync; the table is reproducible from Haiku's sources.

**Negative:**

- The database cannot be installed into, changed or observed; there are no preferred applications and no
  attributes.
- Types are known by file name only; Haiku reads attributes or sniffs content.

**Neutral:**

- Recorded in PR #152, spec 24.9 and overview 13.3.
