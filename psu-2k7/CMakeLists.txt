cmake_minimum_required(VERSION 3.16)
project(psu_2k7 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(psu_tests
    common/src/pi_ctrl.c
    common/src/biquad.c
    common/src/psu_link.c
    common/src/psu_rating.c
    common/src/loss_model.c
    pfc/src/pfc_ctrl.c
    pfc/src/pfc_pwm.c
    llc/src/llc_gain.c
    llc/src/llc_ctrl.c
    llc/src/llc_pwm.c
    sim/harmonics.c
    sim/test_main.c
)

target_include_directories(psu_tests PRIVATE
    common/include
    pfc/include
    llc/include
    sim
)

target_link_libraries(psu_tests PRIVATE m)
target_compile_options(psu_tests PRIVATE -Wall -Wextra -Werror -O2)

# 芯片工程在 CubeIDE 里另建。平台目录的 HRTIM 文件依赖 stm32g4xx_hal.h，不进这台主机上的测试。
