#include <android/native_window.h>
#include <cstdlib>
#include <algorithm>   // std::find
#include "AndroidImgui.h"
#include "imgui.h"
#include "my_imgui_impl_android.h"
#include "stb_image.h"

bool AndroidImgui::Init_Render(ANativeWindow *window, float width, float height) {
    // 修复 1：window 判空
    if (window == nullptr) {
        return false;
    }
    // 修复 2：防止重复 Init（未 Shutdown 就 Init）导致资源泄漏
    if (m_Window != nullptr) {
        return false;
    }

    m_Window = window;
    m_Width = width;
    m_Height = height;

    ANativeWindow_acquire(window);

    // 修复 3：Create() 失败处理。原实现完全忽略返回值，
    //        进入后续流程会在未初始化状态下调用后端 API 崩溃。
    if (!Create()) {
        ANativeWindow_release(window);
        m_Window = nullptr;
        return false;
    }

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    // 修复 4：CreateContext() 失败处理
    if (ImGui::CreateContext() == nullptr) {
        // 已创建的渲染资源（Create() 内部创建）需要回收，
        // 子类 Cleanup() 已在上一轮修复中做了完整状态判断，可安全调用。
        Cleanup();
        ANativeWindow_release(window);
        m_Window = nullptr;
        return false;
    }
    ImGuiIO &io = ImGui::GetIO();

    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = {width, height};

    My_ImGui_ImplAndroid_Init(window);

    Setup();
    return true;
}

void AndroidImgui::NewFrame(bool resize) {
    // 修复 5：若 Init_Render 未成功（context 未创建），后续 NewFrame 会崩溃；
    //        加守卫，即使调用方未检查 Init_Render 返回值也安全。
    if (ImGui::GetCurrentContext() == nullptr) {
        return;
    }
    PrepareFrame(resize);
    My_ImGui_ImplAndroid_NewFrame(resize);
    ImGui::NewFrame();
}

void AndroidImgui::EndFrame() {
    // 修复 6：同 NewFrame 守卫
    if (ImGui::GetCurrentContext() == nullptr) {
        return;
    }
    ImGui::Render();
    Render(ImGui::GetDrawData());
}

void AndroidImgui::Shutdown() {
    // 清理纹理（RemoveTexture 是虚函数，子类已判空）
    for (auto &texture: m_Textures) {
        RemoveTexture(texture);
    }
    m_Textures.clear();

    // 修复 7：若 Init_Render 在半路失败（例如 CreateContext 失败），
    //        PrepareShutdown / My_ImGui_ImplAndroid_Shutdown / DestroyContext
    //        都会在无 context 的状态下崩溃。用 GetCurrentContext 做守卫。
    if (ImGui::GetCurrentContext() != nullptr) {
        PrepareShutdown();
        My_ImGui_ImplAndroid_Shutdown();
        ImGui::DestroyContext();
    }

    // 子类 Cleanup() 已做完整状态判断（上一轮 OpenGL/Vulkan 修复）
    Cleanup();

    // 修复 8：window 判空 + 置空，防止二次 Shutdown 重复 release
    if (m_Window != nullptr) {
        ANativeWindow_release(m_Window);
        m_Window = nullptr;
    }
}

TextureInfo AndroidImgui::LoadTextureData(const std::function<unsigned char *(BaseTexData *)> &loadFunc) {
    TextureInfo ret_data{0};
    BaseTexData tex_data{};

    tex_data.Channels = 4;
    unsigned char *image_data = loadFunc(&tex_data);
    if (image_data == nullptr) {
        return ret_data;
    }

    auto result = LoadTexture(&tex_data, image_data);

    stbi_image_free(image_data);

    // 修复 9（关键）：原实现在 result 为 NULL 时仍无条件访问 result->DS/Width/Height，
    //        必然崩溃。改为失败时直接返回默认 TextureInfo（DS=0, w=0, h=0）。
    if (result == nullptr) {
        return ret_data;
    }

    m_Textures.push_back(result);
    ret_data.DS = (unsigned long long) result->DS;
    ret_data.w = result->Width;
    ret_data.h = result->Height;
    return ret_data;
}

TextureInfo AndroidImgui::LoadTextureFromFile(const char *filepath) {
    return LoadTextureData([filepath](BaseTexData *tex_data) {
        return stbi_load(filepath, &tex_data->Width, &tex_data->Height, nullptr, tex_data->Channels);
    });
}

TextureInfo AndroidImgui::LoadTextureFromMemory(void *data, int len) {
    return LoadTextureData([data, len](BaseTexData *tex_data) {
        return stbi_load_from_memory((const stbi_uc *) data, len, &tex_data->Width, &tex_data->Height, nullptr, tex_data->Channels);
    });
}

TextureInfo_gif AndroidImgui::LoadTextureFromMemory_gif(void *data, int len) {
    int w = 0, h = 0, n = 0;
    int *delays = nullptr;
    int frames = 0;
    TextureInfo_gif textureInfo_gif{0};

    stbi_uc *gif_alldata = stbi_load_gif_from_memory((const stbi_uc *) data, len, &delays, &w, &h, &frames, &n, 0);
    if (gif_alldata == nullptr) {
        return textureInfo_gif;
    }

    // 修复 10：frames <= 0 直接走清理
    if (frames <= 0) {
        stbi_image_free((void *) gif_alldata);
        if (delays != nullptr) {
            free(delays);
        }
        return textureInfo_gif;
    }

    textureInfo_gif.DS = (ImTextureID *) malloc(sizeof(ImTextureID) * frames);
    if (textureInfo_gif.DS == nullptr) {
        // 分配失败：清理 stbi 资源
        stbi_image_free((void *) gif_alldata);
        if (delays != nullptr) {
            free(delays);
        }
        return textureInfo_gif;
    }

    // 修复 11（关键）：记录起始位置，用于失败时整体回滚。
    //        原实现在某一帧 LoadTexture 失败时，前面已加载的帧残留在 m_Textures，
    //        调用方拿到的 frames 又等于原值，造成纹理泄漏 + 悬空 DS 项。
    const size_t start_idx = m_Textures.size();

    for (int vi = 0; vi < frames; vi++) {
        BaseTexData tex_data{};
        tex_data.Width = w;
        tex_data.Height = h;
        tex_data.Channels = 4;
        stbi_uc *image_data = (stbi_uc *) (gif_alldata + (vi * w * h * n));
        auto result = LoadTexture(&tex_data, image_data);

        // 修复 12：同 LoadTextureData，result 为 NULL 时不能访问 result->DS
        if (result == nullptr) {
            // 回滚本次已加载的帧
            for (size_t j = start_idx; j < m_Textures.size(); j++) {
                RemoveTexture(m_Textures[j]);
            }
            m_Textures.resize(start_idx);

            free(textureInfo_gif.DS);
            textureInfo_gif.DS = nullptr;
            stbi_image_free((void *) gif_alldata);
            if (delays != nullptr) {
                free(delays);
            }
            // 保持 textureInfo_gif.frames = 0，上层看到 frames==0 即表示加载失败
            return textureInfo_gif;
        }

        m_Textures.push_back(result);
        textureInfo_gif.DS[vi] = (unsigned long long) result->DS;
    }

    stbi_image_free((void *) gif_alldata);
    textureInfo_gif.w = w;
    textureInfo_gif.h = h;
    textureInfo_gif.frames = frames;
    textureInfo_gif.delays = delays;   // 由调用方负责 free(delays)
    return textureInfo_gif;
}

void AndroidImgui::DeleteTexture(BaseTexData *tex_data) {
    // 修复 13：判空
    if (tex_data == nullptr) {
        return;
    }
    RemoveTexture(tex_data);
    auto it = std::find(m_Textures.begin(), m_Textures.end(), tex_data);
    if (it != m_Textures.end()) {
        m_Textures.erase(it);
    }
}
