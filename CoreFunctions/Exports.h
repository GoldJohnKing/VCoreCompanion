#define DLL_EXPORT __declspec(dllexport)

extern "C"
{
	void DLL_EXPORT Start(const wchar_t* path, bool autoRunEnabled, const wchar_t* autoExecProgram,
                      const wchar_t* fileExtensionFilter);
    void DLL_EXPORT Stop();
    int DLL_EXPORT GetStatus();
}
