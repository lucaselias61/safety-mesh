# Outputs

## Current output

`run` prints enabled stream information. With `LOG_LEVEL=debug`, it also prints each detected person's confidence and bounding box:

```text
Detected object with confidence: 0.87
Bounding box [x, y, width, height]: [100, 80, 120, 240]
```

Bounding boxes use color image pixels, with the origin at the top left. No detection means no detection lines for that frame. This is console output.

## Telegram

With `MANAGER_HOST` set, `run` sends one `comm::DetectionTelegram` per frame to the manager over UDP, with `comm::TelegramSender`. Schema in [`modules/comm/proto/detection_telegram.proto`](../../comm/proto/detection_telegram.proto), datagram layout in the [comm readme](../../comm/readme.md).

| Field | Value |
| --- | --- |
| `serial` | Camera serial. |
| `sequence` | +1 per telegram, also for telegrams that were not sent. A gap means lost telegrams. |
| `timestamp_ns` | Color capture time, Unix epoch nanoseconds. The manager gets the frame age from it. |
| `calibration_valid` | Always `true` for now. Will turn `false` when the IMU sees the camera move. |
| `persons` | One per detected person. Empty if no one is seen. |
| `persons[].keypoints` | Only keypoints with a 3D point. `index` is the COCO joint, `point` is in metres. |

- Points are in the color camera frame: x right, y down, z forward. The manager moves them to the world frame with the camera's pose file.
- A telegram is sent every frame, also with no people. It is the camera's heartbeat.
- A person with no keypoints means the model saw someone but could not place them in 3D.
- A failed send is logged once as a warning, and again when sending works again. The camera keeps running.
