#include "draw.h"               //绘制套
#include "AndroidImgui.h"       //创建绘制套
#include "GraphicsManager.h"    //获取 当前渲染模式

#include <android/log.h>
#include <exception>

#define LOG_TAG "AImGui"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)


int main(int argc, char *argv[]) {
    ::graphics = GraphicsManager::getGraphicsInterface(GraphicsManager::VULKAN);
    if (::graphics == nullptr) {
        LOGE("Failed to create graphics interface, abort.");
        return -1;
    }

    //获取屏幕信息    
    ::screen_config(); 

    ::native_window_screen_x = (::displayInfo.height > ::displayInfo.width ? ::displayInfo.height : ::displayInfo.width);
    ::native_window_screen_y = (::displayInfo.height < ::displayInfo.width ? ::displayInfo.height : ::displayInfo.width);
    ::abs_ScreenX = (::displayInfo.height > ::displayInfo.width ? ::displayInfo.height : ::displayInfo.width);
    ::abs_ScreenY = (::displayInfo.height < ::displayInfo.width ? ::displayInfo.height : ::displayInfo.width);

    ::window = android::ANativeWindowCreator::Create("AImGui", native_window_screen_x, native_window_screen_y, permeate_record);
    if (::window == nullptr) {
        LOGE("Failed to create ANativeWindow, abort.");
        graphics->Shutdown();
        return -1;
    }
    graphics->Init_Render(::window, native_window_screen_x, native_window_screen_y);
    
    Touch::Init({(float)::abs_ScreenX, (float)::abs_ScreenY}, false); //最后一个参数改成true 只监听
    Touch::setOrientation(displayInfo.orientation);

    ::init_My_drawdata(); //初始化绘制数据

    static bool flag = true;
    // 修复：加入异常保护，保证任何异常下都能 Shutdown + Destroy，避免 native 资源泄漏
    try {
        while (flag) {
            drawBegin();
            if (permeate_record == false) {
                android::ANativeWindowCreator::ProcessMirrorDisplay();
            }
            graphics->NewFrame();
            
            Layout_tick_UI(&flag);

            graphics->EndFrame();        
        }
    } catch (const std::exception &e) {
        LOGE("Exception in render loop: %s", e.what());
    } catch (...) {
        LOGE("Unknown exception in render loop");
    }

    // graphics->DeleteTexture(image);
    graphics->Shutdown();
    android::ANativeWindowCreator::Destroy(::window);
    ::window = nullptr;
    return 0;
}
