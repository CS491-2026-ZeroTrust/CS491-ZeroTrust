# ZeroTrust file synchronisation prototype

This module simulates incremental transfer between two local file versions.
It builds independently of the Qt application and networking code. The demo
loads both versions into memory, verifies the reconstructed bytes and leaves
the input files untouched. The original sync_demo limits each input to
128 MiB. The separate resume_demo writes a verified result to disk.
Docker is optional and only used for building, testing and demonstrating.

## Run on Windows with Docker Desktop

From the repository root in PowerShell, build once with Internet access.
The image build compiles the Botan path and runs all five test suites.

    docker build -t zerotrust-file-sync file_sync
    docker run --rm zerotrust-file-sync
    docker run --rm zerotrust-file-sync --large
    docker run --rm --entrypoint ctest zerotrust-file-sync --output-on-failure

To compare two files in the current directory, mount it read-only.

    docker run --rm -v "${PWD}:/data:ro" zerotrust-file-sync /data/old.bin /data/new.bin

## Detect and preserve concurrent changes (FR25)

Run the local comparison demo in a fresh host directory from PowerShell.
The inputs represent two edits to a shared meeting time. The demo prints
five decisions and writes verified copies for the two conflicts.

    $data = Join-Path $PWD "file_sync\demo-data\fr25-$(New-Guid)"
    New-Item -ItemType Directory -Path $data
    docker run --rm -v "${data}:/data" --entrypoint /build/conflict_demo zerotrust-file-sync /data
    Get-ChildItem $data -File -Recurse
    Get-Content "$data\different-edits\*.bin"
    Get-Content "$data\delete-edit\left.deleted.txt"

For real input files, pass the last shared file, left version, right
version and a new conflict directory in that order. The following command
reuses files from the example above and simulates a deletion on the right.

    docker run --rm -v "${data}:/data" --entrypoint /build/conflict_demo zerotrust-file-sync /data/different-edits/base.bin /data/different-edits/left.bin --deleted /data/right-deletion

Only the explicit argument `--deleted` indicates deletion. A missing or
unreadable input is an error. Empty files are valid versions. Each input
can be up to 128 MiB. Use a new output directory name for each conflict
and an existing parent directory on a filesystem supporting hard links.

| Left and right relative to the shared base | Decision |
|---|---|
| Neither changed | No action |
| One changed, including deletion | Report the changed side |
| Identical changes or both deleted | Already agree |
| Different edits | Preserve base.bin, left.bin and right.bin |
| Deletion versus edit | Preserve base.bin, the edited side and a side-specific .deleted.txt record with the base root |

`compareVersions` validates the manifests and compares byte lengths and
Merkle roots built from the ordered SHA-256 chunk hashes. Use the same
chunking settings for all three snapshots. No clock comparison is needed.
`checkAndPreserve` leaves all inputs alone and uses `publishVerified` for
each conflict artifact. Existing conflict directories are refused. Each
file is published individually, so an interrupted write can leave a partial
directory. Retry with a fresh directory. Non-conflicting decisions are
reported without applying edits or deleting files.

## Recover across two disposable containers

This is a local simulation. Start Docker Desktop and build the image as
above. From the repository root create a fresh host directory in PowerShell.
Keep the same directory for both commands. Each new demonstration needs a
fresh directory because an existing result is never overwritten.

    $data = Join-Path $PWD "file_sync\demo-data\$(New-Guid)"
    New-Item -ItemType Directory -Path $data
    Write-Output $data

**Phase 1** creates deterministic 2 MiB original.bin and updated.bin inputs.
The final argument limits newly received chunks. Set it to 3 to pause after
three cache writes. A deliberate pause exits successfully.

    docker run --rm -v "${data}:/data" --entrypoint /build/resume_demo zerotrust-file-sync /data /data/result.bin 3
    Get-ChildItem "$data\cache"
    Test-Path "$data\result.bin"

Expect three files under cache and False for the output. The container has
exited and been removed. The bind mount keeps the inputs and verified chunks
on the host. If you reopen PowerShell, set $data to the path printed above.

**Phase 2** starts a new container. Omit the limit to finish.

    docker run --rm -v "${data}:/data" --entrypoint /build/resume_demo zerotrust-file-sync /data /data/result.bin
    Get-FileHash "$data\*.bin" | Format-List

The SHA-256 file hashes of result.bin and updated.bin should match. These
whole-file hashes are distinct from the Merkle root printed by the demo.
The tested fixture has 26 chunks and 2,097,152 bytes.

| Run | From original | Verified cache hits | Newly received | Missing | Progress | Final root |
|---|---:|---:|---:|---:|---:|---|
| Pause | 12 | 0 | 3 | 11 | 57.7% | Pending |
| Resume | 12 | 3 | 11 | 0 | 100% | Pass |

Progress counts available distinct target hashes divided by all distinct
target hashes. The displayed total chunk count includes repeated positions.
A zero limit checks existing progress without fetching anything. If all
chunks are already available, the demo completes immediately.

## Standalone CMake build

Use CMake 3.16+, a C++17 compiler, pkg-config and Botan development files.
On Debian 12 install the tested dependencies with

    sudo apt-get update
    sudo apt-get install cmake g++ make pkg-config libbotan-2-dev
    pkg-config --modversion botan-2

From the repository root run

    cmake -S file_sync -B build/file_sync -DCMAKE_BUILD_TYPE=Release
    cmake --build build/file_sync --config Release
    cd build/file_sync
    ctest -C Release --output-on-failure
    ./sync_demo
    ./sync_demo --large
    ./sync_demo OLD_FILE UPDATED_FILE
    ./resume_demo run1 run1/result.bin 3
    ./resume_demo run1 run1/result.bin
    ./conflict_demo conflicts
    ./conflict_demo BASE_FILE LEFT_FILE RIGHT_FILE NEW_CONFLICT_DIR

With a multi-configuration Windows generator use ./Release/sync_demo.exe.
Look for **Verified transfers enabled with Botan** during configuration
and **file_sync_manifest** in CTest. CMake searches for botan-2 first,
then botan-3 (requires C++20 to compile the library). If Botan is installed
under a custom prefix, add the directory containing botan-2.pc or botan-3.pc
to PKG_CONFIG_PATH and configure in a fresh build directory. Use matching
compiler and library architectures.

If discovery fails, CMake warns and builds the original byte-comparison demo
and chunking tests. To select that mode explicitly, add
`-DFILE_SYNC_WITH_BOTAN=OFF` to the configure command. This mode has no
cryptographic verification, recovery or conflict executable. The demo labels it accordingly.

## Transfer format and verification

1. `chunkRanges` uses the existing 64-byte rolling window with 16 KiB minimum,
   64 KiB target and 256 KiB maximum. The last chunk may be shorter.
   The rolling fingerprint only selects boundaries.
2. `makeManifest` records the total byte length, ordered (SHA-256 digest,
   byte length) pairs and a Merkle root. Both sides use the same chunking
   options. These are in-memory structures with no wire encoding yet.
3. `missingChunks(receiver, sender)` checks lengths, roots and consistent
   sizes per digest. It uses only manifests and returns the first sender
   range for each distinct missing digest, in file order.
4. The demo concatenates these ranges. `reconstructVerified` derives the
   same requests, verifies each incoming length and hash with `verifyChunk`
   before reuse, and rejects extra bytes. It assembles the sender sequence
   from local and received chunks, then chunks and hashes the full output
   again. A size or root mismatch raises `std::invalid_argument` before any
   output is returned. The demo also checks byte equality against the sender.

### Merkle tree

H is Botan SHA-256. The tags below are single hexadecimal bytes, || means
concatenation, and all digests are raw 32-byte values. Hex text is only for
display.

- Chunk digest = H(chunk bytes).
- Leaf = H(00 || chunk size as unsigned 64-bit big-endian || chunk digest).
- Parent = H(01 || left digest || right digest).
- Pair adjacent nodes left to right at each level. Promote an unmatched
  last node unchanged. Stop at one node, including a single leaf.
- Empty file = zero chunks and root H(02).

## Demonstration results

Measured with GCC 12.2, CMake 3.25.1 and Botan 2.19.3 on Debian 12.

| Fixture | Updated bytes | Chunks | Missing bytes | Root and byte checks |
|---|---:|---:|---:|---|
| Default, 1 KiB insertion into 8 MiB | 8,389,632 | 108 | 91,555 | Pass |
| --large, 1 KiB replacement in 100 MiB | 104,857,600 | 1,284 | 21,152 | Pass |

Each fixture needs one new chunk. The large fixture is below the 1 MiB
NFR19 threshold for payload alone. Manifest, transport and encryption
overhead are excluded. Tests also cover known digest and tree values,
empty and identical files, reordered and repeated chunks, stale local data,
corrupt or incomplete payloads and malformed manifests.

## Recovery and publication

- Use a private data directory and a separate output filename. The demo
  reserves original.bin, updated.bin and cache for its own use. Existing
  fixture files must match the deterministic inputs. The output parent must
  already exist and support hard links.
- ChunkCache stores each verified chunk under its lowercase SHA-256 digest.
  It stages writes before renaming them into place. On restart it checks
  file type, size and digest. Damaged bytes count as missing and are
  replaced only after a valid replacement arrives. A directory blocking
  a cache filename causes a safe write failure.
- resumeTransfer rebuilds the manifests and calls the local sender only
  for unique misses. Cached chunks are read and rechecked for integrity.
  No transfer journal or running container is required.
- reconstructVerified checks the reconstructed bytes. publishVerified
  then writes a temporary file beside the destination, closes it, reads it
  back and verifies its length and Merkle root. A hard link creates the
  destination without overwriting another file. Normal exits clean up the
  staging directory. A forced kill may leave unused staging directories.
- The tests exercise corrupted and truncated chunks, repeated content,
  empty files, zero limits, failed verification, input preservation,
  refusal to overwrite and two separate CLI processes.

## Scope and next steps

FR21–FR23 are demonstrated locally using Botan for NFR38. The sender
manifest must come from a trusted source. A peer able to replace both
the manifest and data can supply a consistent replacement.

The local demo exercises restart recovery (FR24) and verified publication
(NFR13). Data is held in memory during reconstruction. The plaintext cache
has no eviction policy. Use a trusted directory with one writer. Power-loss
durability and end-to-end network behaviour have not been tested.

FR25 comparison assumes the caller supplies the correct last shared
version and confirmed deletion state. Next, persist that common version
per file and peer, authenticate exchanged manifests and deletion records,
and run the comparison before applying incoming changes. Advance the
shared version only after both peers confirm the same result.
