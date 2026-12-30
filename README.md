# Persistent Multi User File System with Access Control

A C implementation of a simulated file system and storage stack covering block level disk I/O, FAT style allocation, layout initialization, client/server file operations, fragmentation testing, and disk scheduling.

## Features
* Low level simulated disk interface for block storage operations
* FAT style allocation table and persistent file system management
* Disk and file system layout initialization
* Client and server components for multi user file access and operations
* Disk scheduling algorithms and request handling
* Targeted unit and fragmentation testing

## Project Structure
* `LibDisk.h` / `LibDisk.c`: Low level simulated disk interface
* `MiniFAT.h` / `MiniFAT.c`: File allocation table and core file system operations
* `layout.c`: Disk and file system layout initialization
* `fsserver.c`: Server process handling file requests and shared access
* `fsclient.c`: Client interface for interacting with the file system server
* `disksched.c`: Disk scheduling algorithms and request ordering
* `test_partA.c` & `test_frag.c`: Targeted verification and fragmentation tests
* `tests/`: Additional test cases and fixtures
* `textbook`: Reference note used by the project
* `Makefile`: Build configuration

## Build and Run
Compile the project from the root directory using `make`:

```bash
make
