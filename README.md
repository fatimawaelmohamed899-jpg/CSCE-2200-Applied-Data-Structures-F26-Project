# Embedded Telemetry Compression & Processing Framework

An ultra-low memory, zero-heap, zero-STL C++ data processing and lossless compression system tailored for microcontrollers with severe RAM constraints.

## Live Interactive Simulator

Try the browser-based telemetry simulator and RAM/compression dashboard here:
`https://your-project-name.vercel.app/`

*(Runs completely client-side from `docs/index.html` — no hardware or compilation required.)*

## System Architecture

```text
+------------------+     +-------------------+     +-------------------+     +--------------------+
|  Signal Source   | --> |   Ring Buffer /   | --> |  Delta Encoder    | --> | Huffman Min-Heap   |
|  & Sampler       |     |   Sliding Window  |     | (Pre-Conditioner) |     | (Static Pool Tree) |
+------------------+     +-------------------+     +-------------------+     +--------------------+
```

## Components & Files

| Scope / Component | Files | Responsibilities & Data Structures |
| :--- | :--- | :--- |
| **Circular Buffer, Sampler & Queue** | `CircularBuffer.hpp`, `Queue.hpp`, `SignalSource.hpp`, `Sampler.hpp` | Static ring buffer (`OVERWRITE_OLDEST` / `DROP_NEWEST`), FIFO packet queue, fixed-rate bitwise sampler, and CSV / generated signal sources. |
| **Monotonic Deque & Moving Average** | `Deque.hpp`, `MonotonicDeque.hpp`, `SlidingWindow.hpp` | Static deque and monotonic deque for O(1) amortized sliding-window min/max and moving average tracking. |
| **Static HashMap & Alarms** | `HashMap.hpp` | Open-addressing hash map (DJB2 + linear probing) mapping sensor IDs to channel statistics and threshold alarms. |
| **Delta Encoder & Huffman Tree** | `DeltaEncoder.cpp`, `HuffmanTree.hpp`, `TelemetryCompressor.hpp` | Differential delta encoder, 6-byte packed `HuffmanNode` static pool tree, array-backed min-heap, and compression wrapper. |
| **CLI Entry Point** | `main.cpp` | Interactive CLI to load CSV or generated samples, run Delta + Huffman compression, and view Raw vs. Delta values. |

## RAM Optimization Constraints

1. **Zero Dynamic Allocation:** Avoidance of `malloc`, `free`, `new`, and `delete`.
2. **Zero STL Usage:** Hand-crafted data structures replacing `<vector>`, `<queue>`, and `<map>`.
3. **Struct Memory Packing:** `#pragma pack(push, 1)` keeps each `HuffmanNode` at **6 bytes** (`int16_t` symbol, `uint16_t` frequency, two `uint8_t` indices).
4. **Pointer Elimination:** Replaces pointers with compact `uint8_t` static array indices.

## Project Directory Structure

```text
CSCE2200_Telemetry_Framework/
├── docs/
│   └── index.html              # Interactive web simulator (deployed via Vercel)
├── include/
│   ├── CircularBuffer.hpp      # Static ring buffer (overwrite-oldest / drop-newest)
│   ├── Deque.hpp               # Static double-ended queue
│   ├── HashMap.hpp             # Static hash table (open addressing + alarms)
│   ├── HuffmanTree.hpp         # Header-only Huffman Tree & Min-Heap
│   ├── MonotonicDeque.hpp      # Sliding-window O(1) min/max tracking
│   ├── Queue.hpp               # FIFO packet queue built on CircularBuffer
│   ├── Sampler.hpp             # Multi-channel fixed-rate sampler
│   ├── SignalSource.hpp        # Generated signals (Xorshift32) & CSV reader
│   ├── SlidingWindow.hpp       # O(1) moving average + sliding min/max wrapper
│   └── TelemetryCompressor.hpp # Delta + Huffman compression pipeline wrapper
├── src/
│   ├── DeltaEncoder.cpp        # Differential Delta Encoder (header-guarded)
│   └── main.cpp                # CLI application entry point
└── README.md                   # System documentation & build guidelines
```
