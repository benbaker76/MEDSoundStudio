// sbFileName.h: a reconstruction (missing from third_party/highlife; the
// 2009 HighLife's path helpers). getName: the file name with extension;
// getTitle: without it. Both copy at most maxLen characters and terminate.
// Implemented in HighLifeLoaders.cpp.
#pragma once

class sbFileName {
public:
    static void getName(const char* path, char* out, int maxLen);
    static void getTitle(const char* path, char* out, int maxLen);
};
