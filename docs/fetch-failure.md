# Reject a changed file in SheepFetch

Can you spot a one-byte edit when the file size still matches? Check a
local copy, try to open an incomplete list and verify the original file
without losing the trusted queue. Leave networking off throughout.

## Make the two copies

From the Apps root, use a [verified suite](../README.md#verify-and-develop)
and its trusted manifest SHA-256. Set `trial` to a new private directory
outside Git and `pin` to the digest. Use the suite build tools and Python
with Pillow.

```sh
mkdir -m 700 "${trial:?Set a new private directory}"
python3 -B tests/fetch_fixture.py out/suite "$trial/Fetch.iso" --pin "${pin:?Set the trusted manifest digest}"
```

Record the printed SHA-256 values. The builder checks both forks after
packaging. Each Note.txt contains nine bytes. Original contains
`approved` and a carriage return. Changed starts with a capital A.
The supplied Fetch List expects Original. Its example URL is a placeholder.
Use Verify only.

## Check the queue

Use the [compact guest setup](compact-guest.md#prepare-one-run) with
Fetch.iso as the read-only disc on each appearance. Copy Applications
from Fetch Trial to the desktop and eject the disc. Open the copied
SheepFetch. Leave both palettes closed. Check for one waiting item named
Note.txt with size 9. Save native RGB PNGs of the full guest desktop in
a separate directory for each appearance. Park the pointer below the window.

| Save as | Action and result |
| --- | --- |
| `changed.png` | Press Command-D and choose Changed inside the copied Applications folder. Check Save in and Waiting. |
| `mismatch.png` | Press Command-V. Look for Bad hash, one item under Review and the warning “Do not use this copy.” |
| `invalid.png` | Press Command-O and open Invalid in Applications. Look for **Line 2** and the instruction to separate fields with tabs. The first row in Invalid names Other.txt, but a second row is incomplete. Note.txt and its Bad hash result must remain. |
| `original.png` | Press Command-D and choose Original. The row should return to Waiting and the attempt count to zero. |
| `verified.png` | Press Command-V. Check Verified, one verified item and “Verified local file” with nine bytes. |

Set `frames` to the directory for one appearance. Repeat for the other.

```sh
python3 -B tests/fetch_failure.py "${frames:?Set the capture directory}"
```

Keep the JSON with your [run record](regression.md#per-run-record).
The check compares queue rows, summary counts, destination labels and
message lengths. Read the actual words and counts by eye. For a transfer
failure, run the separate [controlled download test](regression.md#guest-checks).
