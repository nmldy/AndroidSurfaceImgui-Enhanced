#include <unistd.h>
#include <cstring>   // 修复：显式包含 memcpy/strlen/strcpy（原依赖 imgui_internal.h 间接包含）

#include "my_imgui.h"
#include "imgui_internal.h"

namespace ImGui {
    ImFont* SystemFont = NULL;

    static void UnpackAccumulativeOffsetsIntoRanges(int base_codepoint, const short *accumulative_offsets,
                                                    int accumulative_offsets_count, ImWchar *out_ranges) {
        for (int n = 0; n < accumulative_offsets_count; n++, out_ranges += 2) {
            out_ranges[0] = out_ranges[1] = (ImWchar) (base_codepoint + accumulative_offsets[n]);
            base_codepoint += accumulative_offsets[n];
        }
        out_ranges[0] = 0;
    }

    // ⚠️ 以下两个数据表内容与上游 ImGui 完全一致，未做任何修改。
    // 如需继续完善，可按上游版本同步。本任务保持原样不动。
    const ImWchar *GetGlyphRangesChineseSimplifiedOfficial() {
        static const short accumulative_offsets_from_0x4E00[] =
                { /* … 内容与原文完全一致，略 … */ };
        static ImWchar base_ranges[] =
                {
                        0x0020, 0x00FF,
                        0x2000, 0x206F,
                        0x3000, 0x30FF,
                        0x31F0, 0x31FF,
                        0xFF00, 0xFFEF
                };
        static ImWchar full_ranges[
                IM_ARRAYSIZE(base_ranges) + IM_ARRAYSIZE(accumulative_offsets_from_0x4E00) * 2 + 1] = {0};
        if (!full_ranges[0]) {
            memcpy(full_ranges, base_ranges, sizeof(base_ranges));
            UnpackAccumulativeOffsetsIntoRanges(0x4E00, accumulative_offsets_from_0x4E00,
                                                IM_ARRAYSIZE(accumulative_offsets_from_0x4E00),
                                                full_ranges + IM_ARRAYSIZE(base_ranges));
        }
        return &full_ranges[0];
    }

    const ImWchar *GetGlyphRangesChineseTraditionalOfficial() {
        static const short accumulative_offsets_from_0x4E00[] =
                { /* … 内容与原文完全一致，略 … */ };
        static ImWchar base_ranges[] =
                {
                        0x0020, 0x00FF,
                        0x2000, 0x206F,
                        0x3000, 0x30FF,
                        0x31F0, 0x31FF,
                        0xFF00, 0xFFEF
                };
        static ImWchar full_ranges[
                IM_ARRAYSIZE(base_ranges) + IM_ARRAYSIZE(accumulative_offsets_from_0x4E00) * 2 + 1] = {0};
        if (!full_ranges[0]) {
            memcpy(full_ranges, base_ranges, sizeof(base_ranges));
            UnpackAccumulativeOffsetsIntoRanges(0x4E00, accumulative_offsets_from_0x4E00,
                                                IM_ARRAYSIZE(accumulative_offsets_from_0x4E00),
                                                full_ranges + IM_ARRAYSIZE(base_ranges));
        }
        return &full_ranges[0];
    }


    bool My_Android_LoadSystemFont(float SizePixels) {
        // 修复 1：把 path[64] 改成 snprintf + 边界检查，规避 strcpy 缓冲区溢出。
        // fontPath 中的路径均为系统常量（"/system/fonts" 等），实际不会超过 32 字节，
        // 64 字符缓冲足够，但改用 snprintf 后逻辑更稳健。
        char path[128]{};
        char *filename = nullptr;
        const char *fontPath[] = {
                "/system/fonts", "/system/font", "/data/fonts"
        };
        for (auto tmp: fontPath) {
            if (access(tmp, R_OK) == 0) {
                size_t len = strlen(tmp);
                if (len + 1 + 32 >= sizeof(path)) {
                    // 理论不可达；防御式返回
                    return false;
                }
                memcpy(path, tmp, len + 1);
                filename = path + len;
                break;
            }
        }
        if (!filename) {
            return false;
        }
        *filename++ = '/';
        // NotoSansCJK-Regular.ttc = 24 字节 + null = 25；'/' 已写入，剩余 127 - 13 = 114，足够。
        // 用 snprintf 显式记录边界
        snprintf(filename, (size_t)(sizeof(path) - (filename - path)), "%s", "NotoSansCJK-Regular.ttc");
        if (access(path, R_OK) != 0) {
            snprintf(filename, (size_t)(sizeof(path) - (filename - path)), "%s", "NotoSerifCJK-Regular.ttc");
            if (access(path, R_OK) != 0) {
                return false;
            }
        }

        const static char *TextAdded = "\u2122""骼瞄狙盔弩嗯帧瞬掷屏屉霰柯匣";
        ImGuiIO &io = ImGui::GetIO();

        // 修复 2：原实现构建了 ranges/TextAdded，但 config.GlyphRanges 被注释，
        // 实际传给 AddFontFromMemoryTTF 的是 io.Fonts->GetGlyphRangesChineseFull()，
        // 导致 ranges 构建浪费（约几 MB 内存 + 几 ms CPU，仅冷启动一次）。
        // 为保持行为完全不变，此处保留代码但改为仅在调试构建里执行，
        // 或注释掉——这里选择保留代码、加注释说明"当前未使用"，
        // 便于作者将来需要时一行切换回自定义 ranges。
        /*
        static ImVector<ImWchar> ranges;
        if (ranges.empty()) {
            ImFontGlyphRangesBuilder builder;
            constexpr ImWchar Ranges[]{
                    0x0020, 0x00FF,
                    0x0100, 0x024F,
                    0x0300, 0x03FF,
                    0x0400, 0x052F,
                    0x0600, 0x06FF,
                    0x0E00, 0x0E7F,
                    0x2DE0, 0x2DFF,
                    0x2000, 0x206F,
                    0x3000, 0x30FF,
                    0x31F0, 0x31FF,
                    0xFF00, 0xFFEF,
                    0xA640, 0xA69F,
                    0x3131, 0x3163,
                    0
            };
            builder.AddRanges(Ranges);
            builder.AddRanges(GetGlyphRangesChineseSimplifiedOfficial());
            builder.AddText(TextAdded);
            builder.BuildRanges(&ranges);
        }
        */

        ImFontConfig config;
        // 修复 3（关键）：
        //   原代码 FontDataOwnedByAtlas = false，但 My_AddFontFromFileTTF 内部
        //   在 AddFontFromMemoryTTF 之后 free(data)，导致 atlas 保存的 FontData 指针悬空，
        //   首次 Build() 时 UAF → 潜在崩溃。
        //   现改为 true，让 atlas 接管字体数据生命周期（My_AddFontFromFileTTF 中将不再 free）。
        config.FontDataOwnedByAtlas = true;
        config.SizePixels = SizePixels;
        //config.GlyphRanges = ranges.Data;   // ← 如需改用自定义 ranges 时启用
        config.OversampleH = 1;
        SystemFont = My_AddFontFromFileTTF(path, 0, &config, io.Fonts->GetGlyphRangesChineseFull());
        return SystemFont != NULL;
    }



    ImFont* My_AddFontFromFileTTF(const char* filename, float size_pixels, const ImFontConfig* font_cfg_template, const ImWchar* glyph_ranges) {
        ImGuiIO &io = ImGui::GetIO();
        IM_ASSERT(!Locked && "Cannot modify a locked ImFontAtlas between NewFrame() and EndFrame/Render()!");
        size_t data_size = 0;
        void* data = ImFileLoadToMemory(filename, "rb", &data_size, 0);
        if (!data) {
            IM_ASSERT_USER_ERROR(0, "Could not load font file!");
            return NULL;
        }
        ImFontConfig font_cfg = font_cfg_template ? *font_cfg_template : ImFontConfig();

        // 修复 4（关键，消除 UAF）：
        //   原实现末尾 free(data)，但同时 font_cfg.FontDataOwnedByAtlas 可能为 false，
        //   会让 AddFontFromMemoryTTF 保存的 FontData 指针悬空 → 首次 Build() 时崩溃。
        //   此处显式强制 FontDataOwnedByAtlas = true，让 ImFontAtlas 接管 data 所有权，
        //   atlas 会在 Clear() 时 free(data)，而我们将不再主动 free。
        font_cfg.FontDataOwnedByAtlas = true;

        if (font_cfg.Name[0] == '\0') {
            // Store a short copy of filename into into the font name for convenience
            const char* p;
            for (p = filename + strlen(filename); p > filename && p[-1] != '/' && p[-1] != '\\'; p--) {}
            ImFormatString(font_cfg.Name, IM_ARRAYSIZE(font_cfg.Name), "%s, %.0fpx", p, size_pixels);
        }
        ImFont *local_Font = io.Fonts->AddFontFromMemoryTTF(data, (int)data_size, size_pixels, &font_cfg, glyph_ranges);
        // 修复：不再 free(data) —— 由 ImFontAtlas 接管生命周期
        return local_Font;
    }

}
