cmake_minimum_required(VERSION 3.22.1)

project("k11c_servo_jni")

add_library(k11c_servo_jni SHARED
        servo_jni.cpp)

find_library(log-lib log)

target_link_libraries(k11c_servo_jni
        ${log-lib})