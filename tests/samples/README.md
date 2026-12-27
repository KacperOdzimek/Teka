# Sample Files

Files for testing implementations of [Format Version 0](../../formats/V0.md). The number in the name of a malformed file is the
condition from *Malformed Files* it violates. All checksums are correct, unless the checksum is what is being tested.

| Files                         | Expected Result                                                                          |
| ----------------------------- | ---------------------------------------------------------------------------------------- |
| `valid_*`                     | Opens, all entries are valid                                                             |
| `unsupported_version`         | Rejected as unsupported, not as malformed                                                |
| `malformed_01` - `malformed_12` | Rejected when opening, even if chunk checks are skipped                                |
| `malformed_13` - `malformed_15` | Rejected when opening. If chunk checks are skipped it opens, and exactly one entry fails verification |
| `malformed_16`                | Opens, all chunks are valid, but entry `z` fails to uncompress                           |

`valid_all_types` holds following entries. A writer given these entries must produce exactly the same file:

| Name              | Data Type | Value                         |
| ----------------- | --------- | ----------------------------- |
| (empty)           | Int       | -1                            |
| `binary`          | Binary    | 100 bytes: 0, 1, 2, ..., 99   |
| `binary_empty`    | Binary    | (empty)                       |
| `float`           | Float     | 2.5                           |
| `int`             | Int       | 1337                          |
| `label`           | Label     | `Hello Teka`                  |
| `label_empty`     | Label     | (empty)                       |
| `n` repeated 255 times | Label | `~` repeated 255 times       |

Entry `z` of `valid_compressed` uncompresses to `Teka ` (with the space) repeated 200 times.
