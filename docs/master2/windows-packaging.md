# Windows package acceptance and release notes

## Uninstall review

[Issue 43](https://github.com/alcovaibe/DjVuLibre/issues/43) records a Windows 10
uninstall of DjVuLibre 3.5.28 with DjView 4.12. The reporter saw the versioned log
and uninstaller removed while the application files remained. The review below
covers the checked-in scripts. Reproduction on Windows is pending.

[The NSIS script](../../win32/djvulibre/djvulibre.nsi) declares script version
9.2 and generates `DjVuLibre-3.5.28_DjView-4.12_Setup.exe`. The two component
versions produce `uninstall.3.5.28+4.12` both when the installer renames
`install.log` and when the uninstaller opens the log. These names match the
report. The [staging script](../../win32/djvulibre/djvulibre-install.sh) copies
the application, tools and libraries into a separate directory. Check its
contents against the actual package before assigning ownership of any file.

The installer enables logging around file extraction and shortcut creation.
The script mentions NSIS 3.05 with the logging add-on. Record the actual builder
and its logging configuration for each candidate.

In the historical script, the cleanup section removed the versioned log and
`uninst.exe` even if the two passes through the log recognized no payload.
The two reported lines alone cannot identify the cause of the leftovers.

## Safeguard on master2

Before removing anything, `un.RemoveFiles` checks the log through the same
open handle it will use for cleanup. It requires a nonzero file size, a
complete read and at least one recognized `File: wrote` entry for
`djview.exe` or `libdjvulibre.dll` in the installation directory. The path
must be quoted and followed by CRLF. A package that skipped both files or
used a different log format can therefore require manual review.

A failed preflight stops the uninstaller with exit code 1. It preserves the
log if present, the uninstaller, the registration and the installed files.
The previous recursive fallback for a missing log has been removed. The
existing two cleanup passes retain their original selection rules.

| Record | Assumption in the cleanup reader |
| --- | --- |
| File | The first 11 characters equal `File: wrote`. The path starts five characters after the start of ` to ` and ends before the last three characters. |
| Shortcut | The first 11 characters equal `CreateShort`. The path starts at offset 22 and ends before `, in: `. |
| Directory | The second pass looks for ` created` before two trailing characters. The path starts at offset 18. Directories are processed in reverse order. |

A read-only check recovered the intended names from three synthetic CRLF
records with spaces in their paths. The actual uninstall function and its
calling section compiled in an isolated Unicode harness with NSIS 3.11.
The harness was never executed. The complete historical package, log format
and Windows behavior still need verification.

One recognized record cannot establish ownership of every entry or detect
all partially populated logs. A read failure during cleanup may leave some
files already removed. The guard stops before final log and registry cleanup
in that case. No rollback is provided.

**Use a disposable Windows VM with synthetic files only.** Archived installers
still have their original behavior. Setup can invoke a previous uninstaller
and clear an existing program menu folder. Collect evidence outside both trees.

## Manual acceptance

1. Snapshot a Windows 10 VM. Record OS build, locale, architecture, installer
   filename and SHA-256. Inventory the installation path, Start menu, desktop,
   Quick Launch, DjView App Paths, uninstall entry and both `.djv` and `.djvu`
   associations. Record any existing handler and Open With entries.
2. Run each scenario from its own snapshot. Use a clean install with defaults,
   a custom path containing spaces and non-ASCII text with optional associations
   and shortcuts disabled, and an upgrade from a recorded older package. For
   the upgrade, capture the old inventory and log before setup can start the
   previous uninstaller. Record the choice at the replacement prompt.
3. Save the post-install inventory with file hashes. Include hidden and system
   files. Copy the versioned log unchanged to the evidence directory. Compare
   the staged files, observed installation changes and parsed log paths. Record
   unmatched entries, actual line endings, encoding and counts by type. If the
   log is absent or unreadable, stop and retain the VM snapshot for diagnosis.
4. Add uniquely named test documents in the application root and a nested
   directory, plus an unrelated shortcut in the menu folder. Record their
   hashes and the shortcut target. In the upgrade scenario, place these files
   before upgrading and check them again after setup.
5. Close the viewer, use the normal Windows uninstall entry and save its
   details. Compare the inventory immediately and after reboot because the
   script allows deferred removal. Check associations both with an unchanged
   handler and after deliberately choosing another application in the VM.

Pass only if the installed program files, owned shortcuts and registration
are gone, every unrelated item retains its contents and any later handler
choice survives. A directory containing user files should remain. Distinguish
the packaged runtime installer from a shared runtime used by other software.
Record leftovers and unintended changes separately. Restore the VM snapshot
between runs. A success dialog alone is insufficient evidence.

## Refusal checks for a downstream candidate

For each case, start from a separate VM snapshot of a successful installation.
Keep the original evidence outside the installation tree. Use the candidate
uninstaller only. Check a missing log, an empty log, a log held open with read
access denied, and a readable log containing only unrelated text. Include a
shortcut-only example with no application file record. Verify that the actual
uninstaller process exits with code 1 and reports that it cannot verify the
log. Compare files, shortcuts and registry entries with the state immediately
before each attempt. A present log must retain its contents and attributes.
Repeat with the complete original log as a positive control.

## Downstream Windows release note template

For [issue 35](https://github.com/alcovaibe/DjVuLibre/issues/35), place the
completed note beside the matching download. Follow the [release channel
rules](README.md#keep-releases-distinct). Preserve archived files and author
credits. Use one entry per architecture and package revision.

| Field | Fill in before publication |
| --- | --- |
| Download | Filename, size, SHA-256, publication date in UTC and downstream tag |
| Components | DjVuLibre and DjView versions and commit IDs, upstream base, Qt, codecs, compiler, runtime and NSIS versions |
| Compatibility | CPU architecture, tested Windows builds, required runtime and upgrade path |
| Changes | Previous package identifier, user-visible changes, report links and known limitations |
| DjView PDF export | Available, unavailable or untested. Record the menu action, sample, pages selected, reopened PDF page count and visual result. |
| Command-line PDF export | Record a separate result for the bundled `ddjvu -format=pdf`. State whether extracted text and page order were checked. |
| Installer | Clean install, upgrade, uninstall and unrelated-file preservation results by scenario, with evidence links |
| Sources and notices | Corresponding source, patches, build instructions, original credits, licenses and checksum file |
