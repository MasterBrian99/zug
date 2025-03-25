# Third-party patches

This directory holds patches applied to vendored third-party code.

Policy:

* Vendored files are never modified directly unless absolutely necessary.
* Each patch lives here as `<dependency>-<short-description>.patch`.
* A patch file must start with a comment explaining why the change is
  required, how to reapply it, and any relevant upstream issue.
* The original upstream version must stay identifiable
  (see `../unity/VERSION`).
* Upstream licenses are never removed or modified.

Current patches: none.
