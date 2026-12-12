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

    // 修复：检查 Init_Render 返回值。
    //   若失败，graphics 处于未初始化状态（context / 后端均未就绪），
    //   继续走 Touch::Init / init_My_drawdata / 主循环无意义且不安全，
    //   直接清理后退出。
    if (!graphics->Init_Render(::window, native_window_screen_x, native_window_screen_y)) {
        LOGE("Failed to init render backend, abort.");
        graphics->Shutdown();                            // 内部已做状态判空
        android::ANativeWindowCreator::Destroy(::window);
        ::window = nullptr;
        return -1;
    }
    
    // 修复：Touch::Init 失败不中断主循环（UI 仍可显示，仅触摸失效），
    //   但打日志便于排查设备权限 / 驱动枚举问题。
    if (!Touch::Init({(float)::abs_ScreenX, (float)::abs_ScreenY}, false)) {
        LOGE("Touch::Init failed, touch input disabled.");
    }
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

    // 修复：显式关闭触摸子系统。
    //   原实现从未调用 Touch::Close()，导致退出时：
    //     1) EVIOCGRAB 未释放，app 退出后系统触摸会短暂失灵
    //     2) /dev/uinput 虚拟设备未销毁，/dev/input/ 残留设备节点
    //     3) TypeA 工作线程未 join，进程退出时被强杀
    //   Touch::Close() 内部已判 initialized，即便 Init 未成功调用也是安全的空操作。
    Touch::Close();

    return 0;
}
