# ZeroTrust file synchronisation prototype

This module simulates incremental transfer between two local file versions.
It builds independently of the Qt application and networking code. The demo
loads both versions into memory, verifies the reconstructed bytes and leaves
the input files untouched. Each input is limited to 128 MiB.

## Run on Windows with Docker Desktop

From the repository root in PowerShell, build once with Internet access.
The image build compiles the Botan path and runs both test suites.

    docker build -t zerotrust-file-sync file_sync
    docker run --rm zerotrust-file-sync
    docker run --rm zerotrust-file-sync --large
    docker run --rm --entrypoint ctest zerotrust-file-sync --output-on-failure

To compare two files in the current directory, mount it read-only.

    docker run --rm -v "${PWD}:/data:ro" zerotrust-file-sync /data/old.bin /data/new.bin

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
cryptographic verification. The demo labels it accordingly.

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

## Scope and next steps

FR21–FR23 are demonstrated locally using Botan for NFR38. The sender
manifest must come from a trusted source. A peer able to replace both
the manifest and data can supply a consistent replacement.

Next, define a bounded, authenticated manifest exchange and request chunks
by digest. Persist verified chunks for resume (FR24), track a common version
to preserve concurrent edits (FR25), and reconstruct to temporary storage
before atomic publication after root verification (NFR13). This prototype
does not publish files, communicate over a network or encrypt data.
