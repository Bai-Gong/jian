# 百工·剪原生预览

CMake 3.24+、Qt 6.10、C++20。CMAKE_PREFIX_PATH 需包含 Qt、Fang 0.1.0 与 Ye 0.1.0 的安装前缀。

```sh
cmake -S native -B build-native -DCMAKE_BUILD_TYPE=Release
cmake --build build-native --config Release
ctest --test-dir build-native -C Release --output-on-failure
```

### 工程和编辑

继续使用 .jian 文件头版本 1、文档版本 2。工程只引用媒体路径，不能代替原素材。旧版和原生版请勿同时写同一工程。保存先检查文档，在原路径写回时检查磁盘内容是否与打开时一致。首次覆盖时在同目录保留 .bak，不覆盖已有备份。新文件使用禁止覆盖的输出事务，已有文件通过 QSaveFile 原子替换。

project.cpp 检查结构、重复标识和素材引用，保留额外字段、效果、转场和关键帧。edit.cpp 管理微秒区间，插入视频时按容器流编号将各条音轨拆开，复用未锁定且无重叠的轨道。锁定轨跳过移动、切分和删除。移动后按时间稳定排序并向右消解重叠。切分、裁剪按新起点重算线性关键帧，遇到未知缓动、效果或转场会拒绝不安全的修改。

tests/v2.jian 由旧版 factory.ts 和 projectFile.ts 生成，含两条编号不连续的音轨、关键帧、转场、效果和自定义字段，素材路径仅用于格式测试。jian.project 覆盖 JSON 往返、文件冲突、引用错误、音画分离、分数帧率、轨道锁定、裁剪与关键帧连续性。设置 JIAN_VERIFY_DIR 为独立临时目录时另写 round.jian，便于用旧版 parseProject 验证。
