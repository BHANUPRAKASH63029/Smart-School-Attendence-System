# Phase 7 — Physical Hardware & Production Readiness Roadmap

## Next Engineering Steps (before any school pilot)

1. **Embedded platform selection & validation**
   - Target board options: Raspberry Pi 4B / 5 (ARM64 Linux — matches our QEMU `aarch64` builds directly!) or RK3566/RK3588 class SBC with dedicated NPU.
   - Verify stable 5V power supply, battery/UPS brownout behavior, RTC module (so `time_manager` stays accurate across power-off without internet), and enclosure/thermal throttling.
2. **Camera & optics**
   - Select CSI or UVC USB camera; test backlighting, morning sun glare, dust, mounting height, and motion blur.
3. **Real recognition engine evaluation (separate from mock)**
   - Implement a new `recognition_backend_t` plugin (e.g., SCRFD/YuNet detection + MobileFaceNet/ArcFace ONNX/TFLite embeddings) behind `recognition_adapter.h`.
   - Add **presentation-attack detection / liveness** (`liveness_checked=1` only after validated anti-spoofing — a match alone is not liveness proof).
   - Measure **FAR** (False Acceptance Rate), **FRR** (False Rejection Rate), latency, and failure modes across realistic lighting/pose/uniform/mask conditions.
4. **Hardening & compliance**
   - Move HTTP sync to **TLS (HTTPS)** with per-device keys/certificates and secret rotation.
   - Add **student-roster sync** (device ↔ server) and automated background sync daemon (`systemd` service with watchdog).
   - Add **PostgreSQL** option on the server, automated backups, and structured audit logs.
   - Complete written school approval + legal review for applicable Indian child-data / data-protection obligations before collecting any real student data.
