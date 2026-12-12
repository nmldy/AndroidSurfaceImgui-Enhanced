#include "draw.h"

#include "My_font/zh_Font.h"
#include "My_font/fontawesome-brands.h"
#include "My_font/fontawesome-regular.h"
#include "My_font/fontawesome-solid.h"
#include "My_font/gui_icon.h"
   
#include "My_icon/pic_ZhenAiKun_png.h"

bool permeate_record = false;
bool permeate_record_ini = false;
struct Last_ImRect LastCoordinate = {0, 0, 0, 0};


std::unique_ptr<AndroidImgui> graphics;
ANativeWindow *window = NULL; 
android::ANativeWindowCreator::DisplayInfo displayInfo;// 屏幕信息
ImGuiWindow *g_window = NULL;// 窗口信息
int abs_ScreenX = 0, abs_ScreenY = 0;// 绝对屏幕X _ Y
int native_window_screen_x = 0, native_window_screen_y = 0;

TextureInfo Aekun_image{};

ImFont* zh_font = NULL;
ImFont* icon_font_0 = NULL;
ImFont* icon_font_1 = NULL;
ImFont* icon_font_2 = NULL;



bool M_Android_LoadFont(float SizePixels) {
    ImGuiIO &io = ImGui::GetIO();
    
    //ImFontConfig config; //oppo字体部分
    //config.FontDataOwnedByAtlas = false;
    //config.SizePixels = SizePixels;
    //config.OversampleH = 1;
    //::zh_font = io.Fonts->AddFontFromMemoryTTF((void *)OPPOSans_H, OPPOSans_H_size, 0.0f, &config, io.Fonts->GetGlyphRangesChineseFull());    
    ////io.Fonts->AddFontDefault(&config);

	static const ImWchar icons_ranges[] = {ICON_MIN_FA, ICON_MAX_FA, 0};
    ImFontConfig icons_config;
    icons_config.MergeMode = true;
    icons_config.PixelSnapH = true;
    icons_config.OversampleH = 3.0;
    icons_config.OversampleV = 3.0;		
    icons_config.SizePixels = SizePixels;
    //icons_config.GlyphOffset.y += 7.0f; // 通过 GlyphOffset 调整单个字形偏移量，向下偏移 size 像素
	::icon_font_0 = io.Fonts->AddFontFromMemoryCompressedTTF((const void *)&font_awesome_brands_compressed_data, sizeof(font_awesome_brands_compressed_data), 0.0f, &icons_config, icons_ranges);
	::icon_font_1 = io.Fonts->AddFontFromMemoryCompressedTTF((const void *)&font_awesome_regular_compressed_data, sizeof(font_awesome_regular_compressed_data), 0.0f, &icons_config, icons_ranges);
	::icon_font_2 = io.Fonts->AddFontFromMemoryCompressedTTF((const void *)&font_awesome_solid_compressed_data, sizeof(font_awesome_solid_compressed_data), 0.0f, &icons_config, icons_ranges);

    io.Fonts->AddFontDefault();
    // 修复：原代码 return zh_font != nullptr（zh_font 从未赋值，恒为 false）。
    //       改为返回图标字体是否加载成功，语义更准确。调用方未使用返回值，无感。
    return (::icon_font_2 != nullptr);
}

void init_My_drawdata() {
    // ============================================================
    // 重要：本函数必须在"初始启动"和"每次过录制重建"后完整执行一次。
    // 原因：
    //   AndroidImgui::Shutdown() 内部会 ImGui::DestroyContext()，
    //   销毁整个 ImGui context —— ImGuiStyle 回到默认值、
    //   ImFontAtlas 清空所有字体。
    //   因此不能用"一次性初始化"标志，否则第二次重建后
    //   UI 缩放丢失（回到默认 1.0x）、自定义字体丢失（全部变方块）。
    // ============================================================
    ImGui::StyleColorsDark(); //白色
    ImGui::My_Android_LoadSystemFont(25.0f); //(加载系统字体 安卓15完美适配)
    M_Android_LoadFont(25.0f); //加载字体(还有图标)
    ImGui::GetStyle().ScaleAllSizes(3.25f);

    if (::graphics != nullptr) {
        ::Aekun_image = graphics->LoadTextureFromMemory(
                (void *)picture_ZhenAiKun_PNG_H, sizeof(picture_ZhenAiKun_PNG_H));
    }
}


void screen_config() {
    ::displayInfo = android::ANativeWindowCreator::GetDisplayInfo();
}

void drawBegin() {
    // 修复 1：防御式处理 g_window == NULL 但 permeate_record_ini == true 的场景。
    //        （正常流程需先与 UI 交互才能勾选"过录制"，届时 g_window 已非空；
    //          但若 Init_Render 失败后被置空 g_window，用户又勾选，则可能触发。）
    //        此时没有旧位置可保存，直接清标志跳过。
    if (::permeate_record_ini) {
        if (::g_window == NULL) {
            ::permeate_record_ini = false;
        } else {
            // 保存当前窗口的位置和尺寸，供重建后恢复
            LastCoordinate.Pos_x  = ::g_window->Pos.x;
            LastCoordinate.Pos_y  = ::g_window->Pos.y;
            LastCoordinate.Size_x = ::g_window->Size.x;
            LastCoordinate.Size_y = ::g_window->Size.y;

            // 修复 2：重建顺序调整
            //   原顺序：Shutdown -> Destroy -> Create -> Init_Render
            //           若 Create 失败，::window 被赋值为 nullptr，
            //           随后 Init_Render(nullptr) → 子类 Create() 崩溃。
            //   新顺序：Create -> Shutdown(旧) -> Destroy(旧) -> Init_Render(新)
            //           Create 失败时保留旧窗口继续运行。
            ANativeWindow *new_window = android::ANativeWindowCreator::Create(
                    "AImGui", native_window_screen_x, native_window_screen_y, permeate_record);
            if (new_window == NULL) {
                // 重建失败：旧窗口/旧 graphics 保持原状，清标志避免每帧重试
                ::permeate_record_ini = false;
                return;
            }

            // 新窗口已就绪，安全关闭旧渲染资源和旧 window
            graphics->Shutdown();                            // 内部 DestroyContext + release 旧 window
            android::ANativeWindowCreator::Destroy(::window); // 销毁旧 ANativeWindowCreator 资源

            ::window = new_window;
            if (!graphics->Init_Render(::window, native_window_screen_x, native_window_screen_y)) {
                // Init_Render 失败（极端 OOM 等）：graphics 处于未初始化状态，
                // 但 NewFrame/EndFrame/Shutdown 均已在 AndroidImgui.cpp 中加守卫，
                // 不会崩溃，仅 UI 无法显示。用户需重启应用。
                ::permeate_record_ini = false;
                return;
            }

            // 修复 3（关键）：Shutdown 已销毁旧 context，g_window 指向的内存已失效。
            //       必须置空，防止紧随其后的 orientation 检查（下方）访问悬空指针。
            //       Layout_tick_UI 末尾会重新赋值 g_window = ImGui::GetCurrentWindow()。
            ::g_window = NULL;

            // 重新初始化绘制数据（必须每次重建后执行，详见 init_My_drawdata 注释）
            ::init_My_drawdata();

            // 注意：此处不清 permeate_record_ini。
            // 保留给 Layout_tick_UI 里的 Begin/End 块做位置恢复后再清（原逻辑）。
        }
    } 


    static uint32_t orientation = -1;
    screen_config();
    if (orientation != displayInfo.orientation) {
        orientation = displayInfo.orientation;
        Touch::setOrientation((int)displayInfo.orientation);
        if (g_window != NULL) {
            g_window->Pos.x = 100;
            g_window->Pos.y = 125;        
        }        
        //cout << " width:" << displayInfo.width << " height:" << displayInfo.height << " orientation:" << displayInfo.orientation << endl;
    }
}


void Layout_tick_UI(bool *main_thread_flag) {
    static bool show_draw_Line = false;
    static bool show_demo_window = false;
    static bool show_another_window = false;
    { 
        static float f = 0.0f;
        static int counter = 0;
        static int style_idx = 0;
        static ImVec4 clear_color = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
        ImGui::Begin("AndroidSurfaceImguiEnhanced", main_thread_flag);  // Create a window called "Hello, world!" and append into it.
        if (::permeate_record_ini) {
            ImGui::SetWindowPos({LastCoordinate.Pos_x, LastCoordinate.Pos_y});
            ImGui::SetWindowSize({LastCoordinate.Size_x, LastCoordinate.Size_y});
            permeate_record_ini = false;   
        }
        ImGui::Text("渲染接口 : %s, gui版本 : %s", graphics->RenderName, ImGui::GetVersion());               // Display some text (you can use a format strings too)
		if (ImGui::Combo("##主题", &style_idx, "白色主题\0蓝色主题\0紫色主题\0")) {
			switch (style_idx) {
				case 0: ImGui::StyleColorsLight(); break;
				case 1: ImGui::StyleColorsDark(); break;
				case 2: ImGui::StyleColorsClassic(); break;
			}
		}
		
        if (ImGui::Checkbox("过录制", &::permeate_record)) {
            ::permeate_record_ini = true;
        }
            
        ImGui::Checkbox("演示窗口", &show_demo_window);      // Edit bools storing our window open/close state
        ImGui::SameLine();
        ImGui::Checkbox("绘制射线", &show_draw_Line);
        ImGui::Checkbox("坤坤窗口", &show_another_window);
        ImGui::SliderFloat("float", &f, 0.0f, 1.0f);            // Edit 1 float using a slider from 0.0f to 1.0f
        ImGui::ColorEdit4("取色器", (float *) &clear_color); // Edit 3 floats representing a color
        if (ImGui::Button("Button")) {
            counter++;
        }
        
        ImGui::SameLine();
        ImGui::Text("计数 = %d", counter);
        ImGui::Text("窗口集中 = %d", ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow));
        ImGui::TextColored(ImVec4(1.0f, 0.0f, 1.0f, 1.0f), "应用平均 %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
        g_window = ImGui::GetCurrentWindow();
        ImGui::End();
    }
    
        
    if (show_another_window) { // 3. Show another simple window.
        ImGui::Begin("另一个窗口", &show_another_window);   // Pass a pointer to our bool variable (the window will have a closing button that will clear the bool when clicked)
        ImGui::Text("另一个窗口的 爱坤!");
        ImGui::Image(Aekun_image.DS, ImVec2(170, 170));
        if (ImGui::Button("关闭这个坤口")) {
            show_another_window = false;
        }
        ImGui::End();
    }
            
    if (show_demo_window) {
        ImGui::ShowDemoWindow(&show_demo_window);
    }

    if (show_draw_Line)
        ImGui::GetForegroundDrawList()->AddLine(ImVec2(0,0),ImVec2(displayInfo.width, displayInfo.height),IM_COL32(255,0,0,255),4);

}
