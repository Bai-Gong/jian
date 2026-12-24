#include "registration.hpp"
#include <fang/application.hpp>
int main(int argc, char **argv) {
  fang::Application app(argc, argv, QStringLiteral("百工·剪"));
  jian::registerTypes();
  jian::Studio backend;
  return app.run(backend);
}
