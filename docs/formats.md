# File formats

## An app's backup (`util/backup_pack`)

One file that holds many: a zip archive. An app keeps it on the SD card and sends it, encrypted, to a Lantern server (`action/app_backup_flow`).

- `manifest.json` is the first entry. It carries `schema` (1), `kind` (`full-backup`), the app, its version, the date and, for every other entry, its name, size and SHA-256. Size and SHA-256 are those of the content, not of its compressed form.
- The zip's directory is at the end, as in any zip. No Zip64.
- Compression is per entry, never of the archive as a whole, so that one entry is opened without the others. An entry whose name ends in `.json` is deflated (method 8) when that makes it smaller; any other is stored (method 0).
- A reader takes both methods, entry by entry. Every version of the kit that reads backups does, so compressing kept `schema` at 1, and backups written with every entry stored stay readable.
- A part of a backup is made of whole entries.
- Some files may be read without the rest (`open_index`, `read_files`): the directory, the manifest, then the records of those, each checked against its size and SHA-256 there. Nothing comes out unless all of them are sound.
- The archive is otherwise read back whole or not at all. A file cut short or changed is refused; so is a newer `schema`.
