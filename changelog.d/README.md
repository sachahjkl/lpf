# changelog.d

Write one file per user-visible change. Do not edit `CHANGELOG.md` by hand.

Name each fragment `changelog.d/<yyyyMMdd-HHmmss>-<subject>.md` (`subject`: lowercase letters, digits, and `-`):

```
type: Added

**Short summary**: what changed for the user, in one entry (no leading "- ").
```

- `type` is `Added`, `Changed`, `Deprecated`, `Removed`, `Fixed`, or `Security` ([Keep a Changelog](https://keepachangelog.com/en/1.1.0/)).
- The text is one list entry. It can span lines; sub-items use two-space indented `- ` lines; no blank lines and no headings.
- Omit fragments for changes with no user-visible effect.
