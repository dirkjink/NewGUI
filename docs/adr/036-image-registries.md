# ADR-036: Image and backend registries with two-level handles

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-016 (process-wide defaults), ADR-026 (exchangeable backends), ADR-027 (deserialised lists and
foreign handles), ADR-040 (BPicture keeps images alive), ADR-041 (BBitmap::Image())

## Context

Specification section 9 defines two levels of image handles: `Backend::CreateImage()` returns a handle of the
backend, while views use handles that are unique across the frontend, and "a registry module maps them to the
resources of the respective backend", so that changing the backend requires no change in views. An image may be
released only when no DisplayList refers to it any more. A window also has to pick a backend: by name (a setting or
environment variable) or the best one available.

The sources record no alternatives.

## Decision

**`ImageRegistry`** (PR #16):

- `Register(PixelData)` copies the pixels and assigns a handle that is never reused, with one reference for the
  caller.
- `BackendImage(handle, backend)` creates the backend's resource on first use; a backend looks its images up there
  while rendering.
- **Every DisplayList holds its images:** one reference per image, taken at `Finish()` or `Deserialize()` and
  returned in the destructor. An image lives as long as a list uses it.
- A deserialised list holds only handles the registry knows. Handles from another process could later be assigned
  to other images here and must not be released when the list is destroyed.
- The last release calls `ReleaseImage()` in every backend that has a resource; a backend detaches itself in its
  destructor with `DetachBackend()`.

**`BackendRegistry`:** knows names and priorities; `CreatePreferred(name)` takes the wanted backend (also from
`NGUI_BACKEND`, PR #101), otherwise the one with the highest priority. `"dump"` is always registered at priority 0;
Skia registers with a higher one.

**Lifetime:** `ImageRegistry::Default()` and `BackendRegistry::Default()` are intentionally never destroyed, "so
that lists in static variables do not access a destroyed registry at program exit".

## Consequences

**Positive:**

- Views and lists never see backend resources; switching the backend needs no change in views.
- Image lifetime follows the lists automatically: a `BPicture` keeps its images even when the source bitmap is gone
  (PR #176).

**Negative:**

- `Register()` copies the pixels. `BBitmap::Image()` registers a new image whenever the pixels changed and releases
  the old one (PR #77).
- The two default registries are never destroyed; their memory is reclaimed only by process exit.

**Neutral:**

- Recorded in specification sections 9 and 12, PR #16, PR #77, PR #101 and PR #176.
