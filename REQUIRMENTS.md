# OpenScreenShare — Software Requirements

## Requirements

### Functional specification
- Acquire the selected screen using FFmpeg's libav libraries (`libavdevice`).
- Encode the captured video in AV1 using `libavcodec`.
- Transmit data using QUIC library;
- Use TLS with postquantum encription if QUIC;
- Connections to local-network IP addresses;
- Decode the received AV1 video using `libavcodec`.
- Render the decoded video using OpenGL.

## YAML configuration
- Specify the screen to capture in the YAML configuration file (ffpemg string directly).
- Expose a YAML mode flag to select screen transmission or reception.
- Expose the transport protocol in the YAML configuration using `transport: quic`. QUIC is the only supported transport.

Illustrative transmitter configuration:

```yaml
mode: transmit
transport: quic
screen_id: "0"
local_ip: "192.168.1.10"
peer_ip: "192.168.1.20"
```

Illustrative receiver configuration:

```yaml
mode: receive
transport: quic
local_ip: "192.168.1.20"
peer_ip: "192.168.1.10"
```

The field names and values are illustrative. QUIC is explicitly selected through the transport parameter; no other transport is supported. AV1 and local-network restrictions are fixed by design, not configurable options.
