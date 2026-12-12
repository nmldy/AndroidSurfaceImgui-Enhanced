#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <functional>
#include <unordered_map>
#include <pthread.h>
#include <sys/select.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include "spinlock.h"

#include "imgui.h"
#include "TouchHelperA.h"
#include "Utils.h"

#define maxE 5
#define maxF 10
#define UNGRAB 0
#define GRAB 1

//TODO 触摸穿透

namespace Touch {
    static struct {
        input_event downEvent[2]{{{}, EV_KEY, BTN_TOUCH,       1}, {{}, EV_KEY, BTN_TOOL_FINGER, 1}};
        input_event event[512]{0};
    } input;

    static My_Vector2 touch_scale;

    static My_Vector2 screenSize;

    static std::vector<Device> devices;

    static int nowfd = 0;   // 修复：显式初始化

    static int orientation = 0;

    static bool initialized = false;

    static bool readOnly = false;

    static bool otherTouch = false;

    static std::function<void(std::vector<Device> *)> callback;

    static spinlock lock;

    // 修复（P0）：新增内部线程句柄列表，用于 Close() 时安全 join。
    // 该项为内部实现细节，不改变任何对外 API。
    static std::vector<pthread_t> g_threadIds;

    void Upload() {
        // 修复（P0）：无初始化时直接返回，避免 write(0, ...) 打到 stdin。
        if (nowfd <= 0) {
            return;
        }

        static bool isFirstDown = true;
        int tmpCnt = 0, tmpCnt2 = 0;
        for (auto &device: devices) {
            for (auto &finger: device.Finger) {
                if (finger.isDown) {
                    if (tmpCnt2++ > 20) {
                        goto finish;
                    }
                    input.event[tmpCnt].type = EV_ABS;
                    input.event[tmpCnt].code = ABS_X;
                    input.event[tmpCnt].value = (int) finger.pos.x;
                    tmpCnt++;

                    input.event[tmpCnt].type = EV_ABS;
                    input.event[tmpCnt].code = ABS_Y;
                    input.event[tmpCnt].value = (int) finger.pos.y;
                    tmpCnt++;

                    input.event[tmpCnt].type = EV_ABS;
                    input.event[tmpCnt].code = ABS_MT_POSITION_X;
                    input.event[tmpCnt].value = (int) finger.pos.x;
                    tmpCnt++;

                    input.event[tmpCnt].type = EV_ABS;
                    input.event[tmpCnt].code = ABS_MT_POSITION_Y;
                    input.event[tmpCnt].value = (int) finger.pos.y;
                    tmpCnt++;

                    input.event[tmpCnt].type = EV_ABS;
                    input.event[tmpCnt].code = ABS_MT_TRACKING_ID;
                    input.event[tmpCnt].value = finger.id;
                    tmpCnt++;

                    input.event[tmpCnt].type = EV_SYN;
                    input.event[tmpCnt].code = SYN_MT_REPORT;
                    input.event[tmpCnt].value = 0;
                    tmpCnt++;
                }
            }
        }
        finish:
        bool is = false;
        if (tmpCnt == 0) {
            input.event[tmpCnt].type = EV_SYN;
            input.event[tmpCnt].code = SYN_MT_REPORT;
            input.event[tmpCnt].value = 0;
            tmpCnt++;
            if (!isFirstDown) {
                isFirstDown = true;
                input.event[tmpCnt].type = EV_KEY;
                input.event[tmpCnt].code = BTN_TOUCH;
                input.event[tmpCnt].value = 0;
                tmpCnt++;
                input.event[tmpCnt].type = EV_KEY;
                input.event[tmpCnt].code = BTN_TOOL_FINGER;
                input.event[tmpCnt].value = 0;
                tmpCnt++;
            }
        } else {
            is = true;
        }
        input.event[tmpCnt].type = EV_SYN;
        input.event[tmpCnt].code = SYN_REPORT;
        input.event[tmpCnt].value = 0;
        tmpCnt++;

        if (is && isFirstDown) {
            isFirstDown = false;
            write(nowfd, &input, sizeof(struct input_event) * (tmpCnt + 2));
        } else {
            write(nowfd, input.event, sizeof(struct input_event) * tmpCnt);
        }
    }

    static void *TypeA(void *arg) {
        int i = (int) (long) arg;
        Device &device = devices[i];

        int latest = 0;
        input_event inputEvent[64]{0};

        while (initialized) {
            // 修复（P0）：使用 select 带 100ms 超时，让 Close() 里 initialized=false
            //       能及时让线程退出，避免 pthread_join 死等阻塞 read()。
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(device.fd, &fds);
            struct timeval tv{0, 100000};   // 100ms
            int sel_ret = select(device.fd + 1, &fds, nullptr, nullptr, &tv);
            if (sel_ret <= 0) {
                continue;   // 超时或错误，回到 while 检查
            }

            auto readSize = (int32_t) read(device.fd, inputEvent, sizeof(inputEvent));
            if (readSize <= 0 || (readSize % sizeof(input_event)) != 0) {
                continue;
            }
            size_t count = size_t(readSize) / sizeof(input_event);

            lock.lock();
            for (size_t j = 0; j < count; j++) {
                input_event &ie = inputEvent[j];
                if (ie.type == EV_ABS) {
                    if (ie.code == ABS_MT_SLOT) {
                        // 修复（P0，关键）：slot 值来自物理设备，必须做边界检查，
                        //       越界写 device.Finger[latest] 会破坏内存。
                        //       超出 [0, maxF) 时置 -1，后续 ABS 事件跳过，
                        //       但 SYN_REPORT 仍正常触发上传（不影响其他 slot）。
                        int slot = ie.value;
                        latest = (slot >= 0 && slot < maxF) ? slot : -1;
                        continue;
                    }
                    if (latest < 0) {
                        // 无效 slot，跳过该 ABS 事件
                        continue;
                    }
                    if (ie.code == ABS_MT_TRACKING_ID) {
                        if (ie.value == -1) {
                            device.Finger[latest].isDown = false;
                        } else {
                            device.Finger[latest].id = (i * 2 + 1) * maxF + latest;
                            device.Finger[latest].isDown = true;
                        }
                        continue;
                    }
                    if (ie.code == ABS_MT_POSITION_X) {
                        device.Finger[latest].id = (i * 2 + 1) * maxF + latest;
                        device.Finger[latest].pos.x = (float) ie.value * device.S2TX;
                        continue;
                    }
                    if (ie.code == ABS_MT_POSITION_Y) {
                        device.Finger[latest].id = (i * 2 + 1) * maxF + latest;
                        device.Finger[latest].pos.y = (float) ie.value * device.S2TY;
                        continue;
                    }
                }
                if (ie.code == SYN_REPORT) {
                    // 修复（P0）：latest 为 -1 时不访问 Finger[latest]
                    if (latest >= 0 && latest < maxF) {
                        if (ImGui::GetCurrentContext() != nullptr) {
                            ImGuiIO &io = ImGui::GetIO();
                            if (device.Finger[latest].isDown) {
                                auto pos = Touch2Screen(device.Finger[latest].pos);
                                io.MousePos = ImVec2(pos.x, pos.y);
                                io.MouseDown[0] = true;
                            } else {
                                io.MouseDown[0] = false;
                            }
                        }
                    }

                    if (!readOnly) {
                        // 修复（P0）：Upload() 与 callback 均涉及共享状态
                        //       （isFirstDown / input.event[] / devices[]），
                        //       必须与 Down()/Up()/Move() 的 Upload() 串行化，
                        //       此处已持有 lock，同一临界区内调用即可。
                        if (callback) {
                            callback(&devices);
                        } else {
                            Upload();
                        }
                    }
                    continue;
                }
            }
            lock.unlock();

        }
        return nullptr;
    }

    static bool checkDeviceIsTouch(int fd) {
        uint8_t *bits = NULL;
        ssize_t bits_size = 0;
        int res, j, k;
        bool itmp = false, itmp2 = false, itmp3 = false;
        struct input_absinfo abs{};
        while (true) {
            res = ioctl(fd, EVIOCGBIT(EV_ABS, bits_size), bits);
            if (res < bits_size)
                break;
            bits_size = res + 16;
            // 修复（P1）：realloc 失败必须检查
            uint8_t *new_bits = (uint8_t *) realloc(bits, bits_size * 2);
            if (!new_bits) {
                free(bits);
                return false;
            }
            bits = new_bits;
        }
        if (res < 0) {
            // 修复（P1）：ioctl 失败时提前返回，避免后续 for 循环读越界
            free(bits);
            return false;
        }
        for (j = 0; j < res; j++) {
            for (k = 0; k < 8; k++)
                if (bits[j] & 1 << k && ioctl(fd, EVIOCGABS(j * 8 + k), &abs) == 0) {
                    if (j * 8 + k == ABS_MT_SLOT) {
                        itmp = true;
                        continue;
                    }
                    if (j * 8 + k == ABS_MT_POSITION_X) {
                        itmp2 = true;
                        continue;
                    }
                    if (j * 8 + k == ABS_MT_POSITION_Y) {
                        itmp3 = true;
                        continue;
                    }
                }
        }
        free(bits);
        return itmp && itmp2 && itmp3;
    }

    bool Init(const My_Vector2 &s, bool p_readOnly) {
        Close();
        devices.clear();
        g_threadIds.clear();
        My_Vector2 size = s;
        readOnly = p_readOnly;
        if (size.x > size.y) {
            screenSize = size;
        } else {
            screenSize = {size.y, size.x};
        }

        // 修复（P2）：srand 幂等调用，保证 rand() 序列在多次 Init() 间不同
        static std::once_flag srand_once;
        std::call_once(srand_once, []() { srand((unsigned) time(nullptr)); });

        DIR *dir = opendir("/dev/input/");
        if (!dir) {
            return false;
        }

        // 修复（P1）：枚举时直接收集所有 event* 文件名，避免依赖编号连续。
        //       原实现假设 event0..eventN 全部存在，编号不连续时会漏掉设备。
        std::vector<std::string> eventFiles;
        dirent *ptr = NULL;
        while ((ptr = readdir(dir)) != NULL) {
            if (strstr(ptr->d_name, "event")) {
                eventFiles.push_back(ptr->d_name);
            }
        }
        // 修复（P1）：closedir 释放 dir 句柄
        closedir(dir);

        char temp[128];
        for (const auto &name : eventFiles) {
            snprintf(temp, sizeof(temp), "/dev/input/%s", name.c_str());
            int fd = open(temp, O_RDWR);
            if (fd < 0) {
                continue;
            }
            if (checkDeviceIsTouch(fd)) {
                Device device{};
                if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &device.absX) == 0
                    && ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &device.absY) == 0) {
                    device.fd = fd;
                    if (!readOnly) {
                        ioctl(fd, EVIOCGRAB, GRAB);
                    }
                    devices.push_back(device);
                }
            } else {
                close(fd);
            }
        }

        if (devices.empty()) {
            puts("获取屏幕驱动失败");
            return false;
        }

        int screenX = devices[0].absX.maximum;
        int screenY = devices[0].absY.maximum;
        // 修复（P2）：screenX/Y 非正时立刻返回，避免后续除 0 / NaN
        if (screenX <= 0 || screenY <= 0) {
            for (auto &device: devices) {
                if (!readOnly) ioctl(device.fd, EVIOCGRAB, UNGRAB);
                close(device.fd);
                device.fd = 0;
            }
            devices.clear();
            return false;
        }

        if (!readOnly) {
            struct uinput_user_dev ui_dev;
            nowfd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
            if (nowfd <= 0) {
                // 修复（P1）：打开失败时也需要把已 grab 的设备还原
                for (auto &device: devices) {
                    ioctl(device.fd, EVIOCGRAB, UNGRAB);
                    close(device.fd);
                    device.fd = 0;
                }
                devices.clear();
                return false;
            }

            int string_len = rand() % 10 + 5;
            char string[16];   // 上限 = rand()%10+5 最大 14 + null，用固定 16 而不是 VLA
            memset(&ui_dev, 0, sizeof(ui_dev));

            genRandomString(string, string_len);
            strncpy(ui_dev.name, string, UINPUT_MAX_NAME_SIZE - 1);
            ui_dev.name[UINPUT_MAX_NAME_SIZE - 1] = '\0';

            ui_dev.id.bustype = 0;
            ui_dev.id.vendor = rand() % 10 + 5;
            ui_dev.id.product = rand() % 10 + 5;
            ui_dev.id.version = rand() % 10 + 5;

            ioctl(nowfd, UI_SET_PROPBIT, INPUT_PROP_DIRECT);

            ioctl(nowfd, UI_SET_EVBIT, EV_ABS);
            ioctl(nowfd, UI_SET_ABSBIT, ABS_X);
            ioctl(nowfd, UI_SET_ABSBIT, ABS_Y);
            ioctl(nowfd, UI_SET_ABSBIT, ABS_MT_POSITION_X);
            ioctl(nowfd, UI_SET_ABSBIT, ABS_MT_POSITION_Y);
            ioctl(nowfd, UI_SET_ABSBIT, ABS_MT_TRACKING_ID);
            ioctl(nowfd, UI_SET_EVBIT, EV_SYN);
            ioctl(nowfd, UI_SET_EVBIT, EV_KEY);
            ioctl(nowfd, UI_SET_KEYBIT, BTN_TOOL_FINGER);
            ioctl(nowfd, UI_SET_KEYBIT, BTN_TOUCH);

            genRandomString(string, string_len);
            ioctl(nowfd, UI_SET_PHYS, string);

            int fd = devices[0].fd;
            {
                struct input_id id{};
                if (ioctl(fd, EVIOCGID, &id) == 0) {
                    ui_dev.id.bustype = id.bustype;
                    ui_dev.id.vendor = id.vendor;
                    ui_dev.id.product = id.product;
                    ui_dev.id.version = id.version;
                }
                uint8_t *bits = NULL;
                ssize_t bits_size = 0;
                int res, j, k;
                while (1) {
                    res = ioctl(fd, EVIOCGBIT(EV_KEY, bits_size), bits);
                    if (res < bits_size)
                        break;
                    bits_size = res + 16;
                    // 修复（P1）：realloc 失败检查
                    uint8_t *new_bits = (uint8_t *) realloc(bits, bits_size * 2);
                    if (!new_bits) {
                        free(bits);
                        break;   // 跳到 fd 清理
                    }
                    bits = new_bits;
                }
                if (res >= 0 && bits != nullptr) {
                    for (j = 0; j < res; j++) {
                        for (k = 0; k < 8; k++)
                            if (bits[j] & 1 << k) {
                                if (j * 8 + k == BTN_TOUCH || j * 8 + k == BTN_TOOL_FINGER)
                                    continue;
                                ioctl(nowfd, UI_SET_KEYBIT, j * 8 + k);
                            }
                    }
                }
                free(bits);
            }
            ui_dev.absmin[ABS_MT_POSITION_X] = 0;
            ui_dev.absmax[ABS_MT_POSITION_X] = screenX;
            ui_dev.absmin[ABS_MT_POSITION_Y] = 0;
            ui_dev.absmax[ABS_MT_POSITION_Y] = screenY;
            ui_dev.absmin[ABS_X] = 0;
            ui_dev.absmax[ABS_X] = screenX;
            ui_dev.absmin[ABS_Y] = 0;
            ui_dev.absmax[ABS_Y] = screenY;
            ui_dev.absmin[ABS_MT_TRACKING_ID] = 0;
            ui_dev.absmax[ABS_MT_TRACKING_ID] = 65535;
            write(nowfd, &ui_dev, sizeof(ui_dev));

            if (ioctl(nowfd, UI_DEV_CREATE)) {
                // 修复（P1）：UI_DEV_CREATE 失败时清理 nowfd 与已 grab 的设备，
                //       避免 fd 泄漏 + EVIOCGRAB 未释放导致系统触摸失灵。
                close(nowfd);
                nowfd = 0;
                for (auto &device: devices) {
                    ioctl(device.fd, EVIOCGRAB, UNGRAB);
                    close(device.fd);
                    device.fd = 0;
                }
                devices.clear();
                return false;
            }
        }
        initialized = true;

        // 修复（P0）：保存所有 pthread_t，用于 Close() join
        g_threadIds.reserve(devices.size());
        for (int i = 0; i < (int) devices.size(); i++) {
            devices[i].S2TX = (float) screenX / (float) devices[i].absX.maximum;
            devices[i].S2TY = (float) screenY / (float) devices[i].absY.maximum;
            pthread_t tid;
            if (pthread_create(&tid, nullptr, TypeA, (void *) (long) i) == 0) {
                g_threadIds.push_back(tid);
            }
        }
        if (size.x > size.y) {
            std::swap(size.x, size.y);
        }
        if (otherTouch) {
            std::swap(size.x, size.y);
        }
        touch_scale.x = (float) screenX / size.x;
        touch_scale.y = (float) screenY / size.y;

        //system("chmod 000 -R /proc/bus/input/*");
        return true;
    }

    void Close() {
        if (initialized) {
            // 修复（P0，关键）：先将 initialized 置 false，让 TypeA 线程退出循环，
            //       然后 join 所有线程，最后才清 devices —— 避免 TypeA 持有的
            //       Device &device 引用变成悬空（UAF）。
            initialized = false;
            for (auto tid : g_threadIds) {
                pthread_join(tid, nullptr);
            }
            g_threadIds.clear();

            for (auto &device: devices) {
                if (!readOnly)
                    ioctl(device.fd, EVIOCGRAB, UNGRAB);
                close(device.fd);
                device.fd = 0;
            }
            if (nowfd > 0) {
                ioctl(nowfd, UI_DEV_DESTROY);
                close(nowfd);
                nowfd = 0;
            }
            memset(input.event, 0, sizeof(input.event));
            devices.clear();
        }
    }

    void Down(float x, float y) {
        // 修复（P0）：devices 为空时不能访问 devices[0]
        if (devices.empty()) {
            return;
        }
        lock.lock();
        // 修复（P2）：索引使用 maxF-1 而非硬编码 9，与 maxF 保持同步
        touchObj &touch = devices[0].Finger[maxF - 1];
        touch.id = 19;   // 与 TypeA 中 (0*2+1)*maxF + (maxF-1) = 19 保持一致
        touch.pos = My_Vector2(x, y) * touch_scale;
        touch.isDown = true;
        Upload();
        lock.unlock();
    }

    void Move(touchObj *touch, float x, float y) {
        // 修复（P0）：touch 判空 + devices 判空
        if (touch == nullptr || devices.empty()) {
            return;
        }
        lock.lock();
        touch->pos = My_Vector2(x, y) * touch_scale;
        Upload();
        lock.unlock();
    }

    void Move(float x, float y) {
        Down(x, y);
    }

    void Up() {
        // 修复（P0）：devices 判空
        if (devices.empty()) {
            return;
        }
        lock.lock();
        touchObj &touch = devices[0].Finger[maxF - 1];
        touch.isDown = false;
        Upload();
        lock.unlock();
    }

    void SetCallBack(const std::function<void(std::vector<Device> *)> &cb) {
        callback = cb;
    }

    My_Vector2 Touch2Screen(const My_Vector2 &coord) {
        float x = coord.x, y = coord.y;
        float xt = x / touch_scale.x;
        float yt = y / touch_scale.y;

        if (otherTouch) {
            switch (orientation) {
                case 1:
                    x = xt;
                    y = yt;
                    break;
                case 2:
                    y = yt;
                    x = screenSize.y - xt;
                    break;
                case 3:
                    x = screenSize.y - xt;
                    y = screenSize.x - yt;
                    break;
                default:
                    y = xt;
                    x = screenSize.y - yt;
                    break;
            }
        } else {
            switch (orientation) {
                case 1:
                    x = yt;
                    y = screenSize.y - xt;
                    break;
                case 2:
                    x = screenSize.y - xt;
                    y = screenSize.x - yt;
                    break;
                case 3:
                    y = xt;
                    x = screenSize.x - yt;
                    break;
                default:
                    x = xt;
                    y = yt;
                    break;
            }
        }
        return {x, y};
    }

    My_Vector2 GetScale() {
        return touch_scale;
    }

    void setOrientation(int o) {
        orientation = o;
    }

    void setOtherTouch(bool p_otherTouch) {
        otherTouch = p_otherTouch;
    }
}
