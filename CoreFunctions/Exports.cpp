#include "pch.h"

#include "Exports.h"

#include "FileMonitor.h"
#include "VCoreService.h"

#include "Utils.h"

#include <filesystem>
#include <windows.h>

std::unique_ptr<FileMonitor> g_fileMonitor;
std::unique_ptr<VCoreService> g_vcoreService;

enum class Status
{
	Error = -1,
	Stopped = 0,
	Connecting = 1,
	Running = 2,
};

Status g_status = Status::Stopped;

std::atomic<bool> start_thread_exit_flag(false);
std::thread g_startThread;
std::mutex g_mutex;

void DLL_EXPORT Start(const wchar_t* path, bool autoRunEnabled, const wchar_t* autoExecProgram,
                      const wchar_t* fileExtensionFilter)
{
	if (!std::filesystem::exists(path))
	{
		MessageBox(NULL, L"存储路径无效", NULL, NULL);
		g_status = Status::Error;
		return;
	}

	std::lock_guard<std::mutex> lock(g_mutex);

	if (g_vcoreService && g_vcoreService->IsDisconnected())
	{
		g_vcoreService.reset();
	}
		
	if (!autoRunEnabled || (g_fileMonitor && g_fileMonitor->IsRunning()))
	{
		g_fileMonitor.reset();
	}

	if (autoRunEnabled)
	{
		try
		{
			g_fileMonitor = std::make_unique<FileMonitor>(path, autoExecProgram, fileExtensionFilter);
		}
		catch (...)
		{
			MessageBox(NULL, L"自动打开功能异常", NULL, NULL);
			g_status = Status::Error;
			return;
		}
	}

	g_vcoreService = std::make_unique<VCoreService>(WideCharToUTF8(path), WideCharToUTF8(fileExtensionFilter));
}

void DLL_EXPORT Stop()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	g_fileMonitor.reset();
	g_vcoreService.reset();

	g_status = Status::Stopped;
}

int DLL_EXPORT GetStatus()
{
	std::lock_guard<std::mutex> lock(g_mutex);

	if (g_vcoreService && g_vcoreService->IsConnecting())
	{
		g_status = Status::Connecting;
	}
	else if (g_vcoreService && g_vcoreService->IsRunning())
	{
		g_status = Status::Running;
	}
	else
	{
		g_status = Status::Stopped;
	}

	return static_cast<int>(g_status);
}
