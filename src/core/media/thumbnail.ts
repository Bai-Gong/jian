/** 素材箱首帧：把冶返回的 PNG 直接交给图片元素。并发共享 Promise，失败可重试。
 * 时间线连续缩略图使用 filmstrip.ts 的小图、可取消队列和有界缓存。 */
import { invoke } from "@tauri-apps/api/core";
import { useProjectStore } from "../project/store";

const cache = new Map<string, Promise<string>>();
const maxCached = 64;

export function clearThumbnailCache(): void { cache.clear(); }

function findAsset(assetId: string) {
  const asset = useProjectStore.getState().document.assets.find((a) => a.id === assetId);
  if (!asset) throw new Error(`素材不存在：${assetId}`);
  return asset;
}

/** 取指定时刻（微秒，缺省首帧）的缩略图 URL；素材不存在或冶抽帧失败时抛错。 */
export function getThumbnail(assetId: string, timeUs = 0): Promise<string> {
  let path: string;
  try { path = findAsset(assetId).path; }
  catch (error) { return Promise.reject(error); }
  const key = JSON.stringify([assetId, path, timeUs]);
  const hit = cache.get(key);
  if (hit) {
    cache.delete(key);
    cache.set(key, hit);
    return hit;
  }
  const job = (async () => {
    const png = await invoke<ArrayBuffer | number[]>("extract_frame_ye", { path, timeUs });
    const bytes = Array.isArray(png) ? Uint8Array.from(png) : new Uint8Array(png);
    let binary = "";
    for (let offset = 0; offset < bytes.length; offset += 8192) {
      binary += String.fromCharCode(...bytes.subarray(offset, offset + 8192));
    }
    return `data:image/png;base64,${btoa(binary)}`;
  })();
  cache.set(key, job);
  if (cache.size > maxCached) cache.delete(cache.keys().next().value!);
  job.catch(() => { if (cache.get(key) === job) cache.delete(key); }); // 失败不占缓存位
  return job;
}
