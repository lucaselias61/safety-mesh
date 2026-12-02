# Comm

Communication between Safety Mesh modules and the PLC.

| Target | Header | Contents | Depends on |
|---|---|---|---|
| `comm_protobuf` | `<comm/codec.hpp>` | Message schemas and datagram codec | protobuf |
| `comm_udp` | `<comm/udp.hpp>` | UDP datagrams as raw bytes | POSIX sockets |
| `comm_telegram` | `<comm/telegram.hpp>` | Sends and receives `DetectionTelegram` over UDP | `comm_protobuf`, `comm_udp` |
| `comm_ads` | `<comm/ads.hpp>` | Reads TwinCAT PLC variables over ADS | [Beckhoff/ADS](https://github.com/Beckhoff/ADS) (MIT, fetched at configure time) |

Everything lives in namespace `comm`. `comm_protobuf` defines what is sent
and has no sockets. `comm_udp` moves bytes and knows nothing about the
format. `comm_telegram` puts the two together. Link only what you use.
No application logic lives here.

## Messages

| Schema | Direction | Transport |
|---|---|---|
| `proto/detection_telegram.proto` | cam_node → manager | UDP, one `DetectionTelegram` per datagram |

## Datagram layout

```
[ protobuf payload ][ CRC-32 of payload, 4 bytes big-endian ]
```

- Cap at 8192 bytes (`comm::kMaxDatagramSize`). About 25 people with 17
  keypoints each.
- Above the 1500-byte MTU, so IP fragments the datagram. Fine on one host.
  Across a real network one lost fragment drops the whole datagram.
- Receive buffers must be at least `kMaxDatagramSize`, or `receive` returns
  `Truncated`.
- `decode` checks length, CRC, parse, then `protocol_version`. Drop anything
  that fails.
- Sequence and timestamp checks are the receiver's job. Missing or stale
  frames mean unsafe.

## Protobuf

Protobuf is a binary serialization format. You define messages in a `.proto`
file and `protoc` generates C++ classes for them. Only field numbers and
values go on the wire, not names.

**Pros**
- One schema shared by sender and receiver; no hand-written parsing.
- Small messages.
- Fields can be added without breaking older nodes.
- Multi-Language utilization (C++, Rust, Python, etc...)

**Cons**
- Extra build dependency and code generation.
- Not human-readable.
- No required fields: an unset value reads as `0`, `""` or `false`, so
  receivers must validate values.
- No corruption check, so we add a CRC.

## Package

`package comm;` sets the C++ namespace (`comm::DetectionTelegram`)
and prevents name clashes with other `.proto` files. It is not sent on the
wire, so renaming it doesn't break compatibility.

## Changing a schema

- Never change or reuse a field number. Add new fields with new numbers.
- Don't change a field's type.
- Bump `comm::kProtocolVersion` only for incompatible changes.

Generated `*.pb.h` / `*.pb.cc` files go to the build directory and are not
committed.

## Transport

`UdpSender` sends to one fixed host and port. `UdpReceiver` binds a local
port and waits for one datagram with a timeout.

- `send` returning `true` only means the OS accepted the datagram. UDP can
  drop, duplicate or reorder datagrams without telling the sender.
- `send` returning `false` can report an error from an earlier datagram,
  often that nothing is listening.
- `receive` returns `Timeout` when nothing arrives in time or a signal
  interrupts the wait, so a loop can check for shutdown.
- `receive` returns `Truncated` when a datagram is larger than the buffer.
  Use a buffer of `comm::kMaxDatagramSize` bytes.

## Usage

```cmake
target_link_libraries(my_target PRIVATE comm_telegram)
```

Sender (cam_node):

```cpp
#include <comm/telegram.hpp>

comm::TelegramSender sender("192.168.1.10", 5000);

comm::DetectionTelegram telegram;
telegram.set_serial("233522074709");
// Sets protocol_version and sequence, encodes, sends.
const auto result = sender.send(std::move(telegram));
if (result != comm::SendResult::sent) {
  // Log comm::to_string(result).
}
```

- `sequence` goes up on every `send`, also when it fails, so the receiver
  sees the gap.

Receiver (manager):

```cpp
comm::TelegramReceiver receiver(5000);

comm::DetectionTelegram telegram;
const auto result = receiver.poll(telegram, std::chrono::milliseconds(100));
if (result.ok()) {
  // Check sequence and timestamp, then use the telegram.
}
```

- `result.status` is `Timeout` when nothing arrived, so a loop can check for
  shutdown.
- `result.error` says why a received datagram was dropped.

`UdpSender`, `UdpReceiver`, `encode` and `decode` stay available for other
messages.

## Tests

```sh
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

`comm_telegram_test` sends telegrams from `TelegramSender` to
`TelegramReceiver` over `127.0.0.1`: version and sequence stamping, size limit,
timeout and decode errors. `comm_udp_loopback_test` sends real datagrams over `127.0.0.1`: a full
encode/send/receive/decode round trip, timeouts, truncation and a corrupted
datagram that `decode` rejects. `comm_protobuf_datagram_test` checks the
codec: round trip, byte layout, CRC-32, size limit and every decode error.
