#pragma once
#include "project.hpp"
#include <QHash>
#include <QImage>
#include <ye/timeline.hpp>
namespace jian {
struct Source {
  Asset asset;
  std::optional<ye::Media> media;
  ye::Still still;
  QImage poster;
  QString error;
  qint64 modified = 0, bytes = 0;
  void verify() const;
};
using Library = QHash<QString, Source>;
Source loadSource(QString path, const ye::Job &job = {});
Library loadSources(const Project &project, const ye::Job &job = {});
QImage image(const ye::Image &frame, QSize box = {});
QImage thumbnail(const Source &, qint64 atUs, const ye::Job &job = {});
ye::Waveform waveform(const Source &, int stream, size_t buckets,
                      const ye::Job &job = {});
struct Plan {
  ye::Timeline timeline;
  QStringList issues;
  bool ready() const { return issues.isEmpty(); }
};
Plan assemble(const Project &, const Library &);
ye::ConvertStats publish(const Project &, const Library &, const QUrl &path,
                         const ye::Job &job = {});
} // namespace jian
