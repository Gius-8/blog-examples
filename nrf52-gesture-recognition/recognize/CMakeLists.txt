cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(gesture_recognize)

target_sources(app PRIVATE src/main.cpp src/gesture_features.c src/model_data.c)
