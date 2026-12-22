# Security policy

## Reporting a vulnerability

Report privately through GitHub, from the repository's **Security** tab:
[Report a vulnerability](https://github.com/boreale-labs/boreale-kit/security/advisories/new).
That opens a private advisory visible only to you and the maintainer. Please do not open a
public issue.

Expect an acknowledgement within a few days. A confirmed report is fixed in a new release,
and the advisory is published once that release is out.

Include, if you can: the app and its version, the firmware and Atmosphère versions, what a
person gains, and the smallest sequence of steps that shows it.

## Supported versions

The latest release. Fixes are not backported.

## What is in scope

- **Secrets** — an app's PIN, a broker's password or a GitHub token reaching a log, the
  diagnostic report, an upload or a backup.
- **Identifiers** — the console's serial number, a console or account id, or the broker's
  address left in a report, a shared journal or its QR codes.
- **Updates** — anything that makes an app trust a download that did not come from the
  app's own releases, or, in developer mode, its own CI builds; a sysmodule installed,
  updated or removed without the PIN where the app asks for it, or an installed copy that
  does not match its SHA-256.
- **Parsing** — a malformed file from the SD card or a malformed message from the broker
  crashing an app or being carried out.

## What is not

- **Physical access to the SD card.** Whoever can edit the card can already edit an app's
  settings.
- **Custom firmware itself.** A modded console can run any homebrew.
- **Whoever can publish to the broker.** With the remote link on, the broker's users are
  trusted to send orders; securing the broker is the owner's part.
- **The apps' own behaviour.** A flaw in what an app does with the kit belongs to that app's
  repository; the kit is not affiliated with Nintendo.
