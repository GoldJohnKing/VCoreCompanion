#pragma once

#include <string>
#include <vector>

#if _DEBUG
#include <iostream>

#define LOG_ERROR(log_string) \
    std::cerr << "[ERROR] " << log_string << "\n"

#define LOG_INFO(log_string) \
    std::cout << "[INFO] " << log_string << "\n"
#else
#define LOG_ERROR(log_string)
#define LOG_INFO(log_string)
#endif
