import { beforeEach, describe, expect, it, vi } from "vitest";

const asset = vi.hoisted(() => ({ id: "a-video", path: "C:/media/baseline.mp4" }));

vi.mock("../project/store", () => ({
  useProjectStore: { getState: () => ({ document: { assets: [asset] } }) },
}));
vi.mock("@tauri-apps/api/core", () => ({ invoke: vi.fn() }));

import { invoke } from "@tauri-apps/api/core";
import { clearThumbnailCache, getThumbnail } from "./thumbnail";

describe("素材箱缩略图", () => {
  beforeEach(() => {
    vi.mocked(invoke).mockReset();
    asset.path = "C:/media/baseline.mp4";
    clearThumbnailCache();
  });

  it("从冶的 PNG 字节生成图片，并共享同一抽帧请求", async () => {
    vi.mocked(invoke).mockResolvedValueOnce(Uint8Array.of(137, 80, 78, 71).buffer);
    const first = getThumbnail(asset.id, 1_500_000);
    expect(getThumbnail(asset.id, 1_500_000)).toBe(first);
    await expect(first).resolves.toBe("data:image/png;base64,iVBORw==");
    expect(invoke).toHaveBeenCalledExactlyOnceWith("extract_frame_ye", {
      path: asset.path,
      timeUs: 1_500_000,
    });
  });

  it("失败后可以重试，也接收 WebView 的字节数组响应", async () => {
    vi.mocked(invoke).mockRejectedValueOnce("损坏的容器");
    await expect(getThumbnail(asset.id)).rejects.toBe("损坏的容器");
    vi.mocked(invoke).mockResolvedValueOnce([137, 80, 78, 71]);
    await expect(getThumbnail(asset.id)).resolves.toBe("data:image/png;base64,iVBORw==");
  });

  it("重新链接素材后从新路径抽帧", async () => {
    vi.mocked(invoke).mockResolvedValueOnce([1]).mockResolvedValueOnce([2]);
    await expect(getThumbnail(asset.id)).resolves.toBe("data:image/png;base64,AQ==");
    asset.path = "C:/media/relinked.mp4";
    await expect(getThumbnail(asset.id)).resolves.toBe("data:image/png;base64,Ag==");
  });
});
