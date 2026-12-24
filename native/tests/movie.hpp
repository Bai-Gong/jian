#pragma once
#include <QFileInfo>
#include <algorithm>
#include <vector>
#include <ye/timeline.hpp>
namespace fixture {
using namespace ye;
inline void movie(QString path, unsigned count = 5) {
  OutputTransaction file(QFileInfo(path).filesystemFilePath());
  H264Encoder encoder({320, 180, {10}, 20, H264Quality::Qp, 14});
  std::vector<Bytes> audio;
  std::vector<Mp4Track> inputs;
  std::vector<Mp4Format> formats{
      Mp4Format::avc(320, 180, 1000, encoder.config())};
  for (unsigned k = 0; k < count; k++) {
    Audio a{48000, 2, std::vector<float>(192000)};
    a.samples[2 * (2400 + 9600 * k)] = .5f;
    a.samples[2 * (2400 + 9600 * k) + 1] = -.25f;
    audio.push_back(encodeM4a(a, 128));
    auto track = inspectMp4(audio.back()).tracks.front();
    track.id = 0;
    inputs.push_back(track);
    formats.push_back(track);
  }
  Mp4Writer out([&](ByteView chunk) { file.write(chunk); }, formats);
  Image frame(Pixel::Yuv420p, 320, 180);
  for (int i = 0; i < 20; i++) {
    auto fill = [&](unsigned plane, uint8_t v) {
      std::ranges::fill(frame.plane(plane), v);
    };
    fill(0, i < 10 ? 81 : 41);
    fill(1, i < 10 ? 90 : 240);
    fill(2, i < 10 ? 240 : 110);
    out.write(encoder.encode(frame));
  }
  for (unsigned k = 0; k < count; k++)
    for (auto &packet : inputs[k].samples)
      out.write(k + 1, packet.bytes(audio[k]), packet.dts, packet.pts,
                packet.duration, true);
  out.finish();
  file.commit();
}
} // namespace fixture
