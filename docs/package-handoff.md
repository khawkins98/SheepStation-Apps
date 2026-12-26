# Review a download before installing it

Use this route to inspect one trusted `.shp` application from
[SheepFetch](family.md#sheepfetch). You can stop after any check and leave
your installed apps untouched. A matching checksum cannot tell you who
published a package.

1. In SheepFetch select the downloaded row. If you already have the file,
   choose **Verify Local**. Once the row says **Saved** or **Verified**,
   choose **File > Inspect in SheepArchive** (Command-K).
2. Wait for SheepArchive to verify the selected file. Command-J opens
   **File Information**. Check the stored name and fork sizes. For a
   versioned application, choose **File > Review in SheepPkg** (Command-K).
3. SheepPkg shows just that package. Check its name and version, then
   click **Verify**. The download checksum covers the whole file, including
   the trailer. SheepPkg compares the contents against the digest from
   SheepArchive. Expect the two checksums to differ.
4. To install, quit any running copy of the app. Click **Target** and
   select a separate writable folder outside your managed apps. Check
   the destination and click **Install**. For managed releases use
   [Software Update](updates.md).

## If a check fails

- **Cannot open the next app** — Finish any transfer in the other app.
  Keep standalone copies together in one folder. For managed copies keep
  the installed folder layout intact. Retry Command-K.
- **Package changed or damaged** — Return to SheepFetch and run
  **Verify Local**. If it fails, get a fresh copy from a trusted source
  in an empty destination. Repeat both review steps.
- **Install is unavailable** — Click **Verify** and choose **Target**.
  To review a different file, start again in SheepFetch. **Catalog** and
  **SheepFetch Downloads** leave the single-package review.

For a practice installation and rollback, follow the
[manual package trial](depot.md#try-it-safely).
