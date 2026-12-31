#include <Poseidon/Dev/Diag/ScopedTimer.hpp>
#include <Poseidon/Foundation/Platform/VersionNo.h>
#include "GameBase.hpp"
#include <Poseidon/Foundation/Platform/InitBridge.hpp>
#include <Poseidon/Foundation/Platform/PoseidonInit.hpp>
#include <Poseidon/Foundation/Platform/AppConfig.hpp>
#include <Poseidon/Foundation/Platform/GamePaths.hpp>
#include <Poseidon/Foundation/Common/GamePaths.hpp>
#include <Poseidon/Foundation/Logging/Logging.hpp>
#include <Poseidon/Foundation/Framework/DebugLog.hpp> // gSoftAssert
#include <Poseidon/Core/Config/Config.hpp>
#include <Poseidon/Core/ModSystem.hpp>
#include <Poseidon/Core/Version.hpp>
#include <Poseidon/Dev/Diag/PerfTrace.hpp>
#include <Poseidon/Core/TaskPool.hpp>
#include <Poseidon/Network/NetworkImpl.hpp>
#include <thread>
#include <Poseidon/IO/Streams/QBStream.hpp>          // GUseFileBanks
#include <Poseidon/Foundation/Platform/FPUSetup.hpp> // InitFPU
#include <Poseidon/Foundation/Platform/CrashHandler.hpp>
#include <Poseidon/Foundation/Platform/StartupError.hpp>
#include <Poseidon/IO/ParamFile/InitLibraryElement.hpp>
#include <string>
#include <Poseidon/Foundation/Framework/Log.hpp>
#include <cstdio>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h> // chdir
#endif

namespace Poseidon
{
void ApplyGamePathsToLegacyGlobals();
}

namespace
{
void PrintMPCompatibilityTuple(const Poseidon::Application& app)
{
    const auto& appConfig = Poseidon::Foundation::AppConfig::Instance();
    std::printf("mp_actual_version=%d\n", MP_VERSION_ACTUAL);
    std::printf("mp_required_version=%d\n", MP_VERSION_REQUIRED);
    std::printf("version_tag=%s\n", (const char*)Poseidon::GetVersionTag());
    std::printf("version_string=%s\n", (const char*)Poseidon::GetVersionString());
    std::printf("dev_mode=%s\n", appConfig.DevMode() ? "true" : "false");
    std::printf("demo=%s\n", app.IsDemo() ? "true" : "false");
    std::printf("mod_names=%s\n", (const char*)Poseidon::ModSystem::GetModNames());
    std::printf("mod_paths=%s\n", (const char*)Poseidon::ModSystem::GetModList());
}
} // namespace

bool GameBase::InitializeMemorySystem()
{
    SetMemorySystemReady(true);

    // Embed version string in binary for identification with tools like 'strings'
    const char* volatile version = "VersionMapID" APP_VERSION_TEXT;
    (void)version;

    // ParamFile registration hooks + Poseidon-layer default callbacks. InitDefaults
    // runs after dynamic init so it wins over any cross-library SIOF clobber.
    InitLibraryElement();
    Poseidon::InitDefaults();

    LOG_DEBUG(Memory, "Memory system initialized");
    return true;
}

bool GameBase::ParseCommandLine(const char* commandLine)
{
    m_commandLine = commandLine;

    if (m_argc > 0 && m_argv)
    {
        AppConfig::Instance().ParseCommandLine(m_argc, m_argv);
    }
#ifdef _WIN32
    else
    {
        // __argc / __argv are MSVC-specific globals available on Windows.
        extern int __argc;
        extern char** __argv;
        AppConfig::Instance().ParseCommandLine(__argc, __argv);
    }
#endif

    // Working directory change (-C) before any path resolution.
    const std::string& workDir = AppConfig::Instance().GetWorkingDirectory();
    if (!workDir.empty())
    {
#ifdef _WIN32
        if (!SetCurrentDirectory(workDir.c_str()))
#else
        if (chdir(workDir.c_str()) != 0)
#endif
        {
            LOG_ERROR(Core, "Failed to change working directory to: {}", workDir);
            Poseidon::Foundation::ShowStartupError("Cold War Assault - Startup Error",
                                                   ("Failed to change working directory to:\n" + workDir).c_str());
            m_startupExitCode = 2;
            return false;
        }
    }

    // Logging early (after CLI parsing).
    GetLoggingSystem().InitializeFromConfig(LogDomain());

    if (AppConfig::Instance().HasParseFatalError())
    {
        LOG_ERROR(Core, "Command-line parsing failed: {}", AppConfig::Instance().GetParseFatalError());
        Poseidon::Foundation::ShowStartupError(
            "Cold War Assault - Startup Error",
            ("Command-line error:\n" + AppConfig::Instance().GetParseFatalError()).c_str());
        m_startupExitCode = AppConfig::Instance().GetParseFatalExitCode();
        return false;
    }

    // Process-wide TaskPool — owned for the whole process. Audio decode and parallel
    // terrain segment generation both submit to this single instance. Auto-capped at
    // kDefaultMaxTaskThreads (a CWA-era game doesn't scale past it); --max-threads
    // overrides (0 = one per core).
    Poseidon::InitGlobalTaskPool(Poseidon::ResolveTaskPoolThreadCount(AppConfig::Instance().GetMaxThreads(),
                                                                      std::thread::hardware_concurrency()));
    if (auto* pool = Poseidon::GetGlobalTaskPool())
    {
        LOG_INFO(Core, "TaskPool initialised: {} task threads ({} logical cores)", pool->ThreadCount(),
                 std::thread::hardware_concurrency());
    }

    if (const auto& perfTrace = AppConfig::Instance().GetPerfTracePath(); !perfTrace.empty())
    {
        if (Poseidon::Dev::Perf::Trace::Enable(perfTrace.c_str()))
        {
            LOG_INFO(Core, "PerfTrace enabled: writing Chrome trace JSON to {}", perfTrace);
        }
        else
        {
            LOG_ERROR(Core, "PerfTrace: failed to open {} for writing", perfTrace);
        }
    }

    if (!workDir.empty())
        LOG_INFO(Core, "Changed working directory to: {}", workDir);

    if (AppConfig::Instance().PrintMPVersion())
    {
        PrintMPCompatibilityTuple(*this);
        m_startupExitCode = 0;
        return false;
    }

    const std::string oldPathsRoot = std::filesystem::current_path().string();
    GamePaths::Instance().Initialize("CWR", "ColdWarAssault", "Cold War Assault", AppConfig::Instance().OldPaths(),
                                     oldPathsRoot.c_str());
    Poseidon::ApplyGamePathsToLegacyGlobals();

    // Diagnostics go to the discoverable user-content folder (Documents on Windows,
    // XDG data on Linux): logs under logs/, crash reports under crashes/.
    const std::string diagDir = GamePaths::Instance().UserContentDir();
    const std::string crashesDir = (std::filesystem::path(diagDir) / "crashes").string();
    std::error_code crashesEc;
    std::filesystem::create_directories(crashesDir, crashesEc); // crash-time handler cannot create it
    Poseidon::Foundation::InstallCrashHandler(crashesDir.c_str());

    // Keep diagnostics from growing without bound (A3-style keep-last-N).
    constexpr int kLogKeepN = 10;
    constexpr int kCrashKeepN = 10;
    Poseidon::Foundation::WipeOldFiles(crashesDir, "crash_", ".txt", kCrashKeepN); // Linux crash reports
#ifdef _WIN32
    Poseidon::Foundation::WipeOldFiles(crashesDir, "crash-", ".dmp", kCrashKeepN); // Windows minidumps
#endif

    // On a console-less launch (Steam/GUI) capture logs to a per-run file. A working
    // --log-file overrides it; terminals, tests, the tri harness, and --check stay
    // console-only.
    const std::string& logFileError = GetLoggingSystem().GetFileSinkError();
    if (Poseidon::Foundation::WantsRunLogFile(!AppConfig::Instance().GetLogFile().empty(), logFileError.empty(),
                                              AppConfig::Instance().NoLogFile()) &&
        Poseidon::Foundation::ShouldWriteAutoLog())
    {
        const std::string logsDir = (std::filesystem::path(diagDir) / "logs").string();
        const std::string logPath =
            (std::filesystem::path(logsDir) / Poseidon::Foundation::MakeTimestampedLogName("cwr")).string();
        GetLoggingSystem().AttachFileSink(logPath.c_str());
        if (Poseidon::Foundation::LoggingSystem::GetLogFilePath()[0])
            LOG_INFO(Core, "Log file: {}", logPath);
        // Trim after opening this run's file so keep-last-N counts the current run.
        Poseidon::Foundation::WipeOldFiles(logsDir, "cwr_", ".log", kLogKeepN);
    }

    if (!logFileError.empty())
    {
        LOG_WARN(Core, "--log-file: {}", logFileError);
        Poseidon::Foundation::ShowStartupWarning(
            "Cold War Assault - Startup Warning",
            ("The log file given by --log-file cannot be written:\n\n" + logFileError).c_str());
    }

    // A typo'd launch flag is otherwise dropped silently; surface it (now that any log
    // file is attached) so the player can see it wasn't applied.
    if (const auto& unknown = AppConfig::Instance().GetUnrecognizedArgs(); !unknown.empty())
    {
        std::string joined;
        for (const std::string& arg : unknown)
            joined += (joined.empty() ? "" : " ") + arg;
        LOG_WARN(Core, "Ignoring unrecognized launch argument(s): {}", joined);
    }

    LOG_INFO(Core, "Command-line parsing complete");
    LOG_INFO(Core, "  user_dir:  {}", GamePaths::Instance().UserDir());
    LOG_INFO(Core, "  user_content_dir: {}", GamePaths::Instance().UserContentDir());
    LOG_INFO(Core, "  cache_dir: {}", GamePaths::Instance().CacheDir());
    LOG_INFO(Core, "  temp_dir:  {}", GamePaths::Instance().TempDir());

    // Disable caps lock for cheats / dev hotkeys.
    InitCapsLock();
    return true;
}

bool GameBase::ReadConfiguration()
{
    SCOPED_PERF_TIMER(Config, "Startup configuration");
    LOG_INFO(Config, "Initializing configuration system...");

    // Config: in-process defaults → CLI overrides.
    AppConfig& appConfig = AppConfig::Instance();
    GetConfig().Initialize(appConfig);

    // Game configuration: language, stringtables, modules, config/resource files.
    const auto& lang = appConfig.GetLanguage();
    const char* language = lang.empty() ? nullptr : lang.c_str();
    if (!GetConfig().InitializeGameConfiguration(language))
    {
        LOG_ERROR(Config, "Failed to initialize game configuration");
        return false;
    }

    LOG_INFO(Config, "Game configuration initialized (stringtables, modules, configs loaded)");

#if CHECK_STRINGTABLE
    extern void CheckStringtable(const char* lang);
    CheckStringtable("English");
#endif

    ApplyConfigurationFlags();

    // MP auto-tests use soft asserts so Debug builds return a process result instead of breaking.
    if (!appConfig.GetMPAssign().empty())
        Poseidon::Foundation::gSoftAssert = true;

    return true;
}

int GameBase::RunBootstrap(int argc, char** argv, const char* commandLine)
{
    s_instance = this;
    RegisterGameModules();

    if (!InitializeMemorySystem())
        return 1;

    RegisterAudioBackends();
    m_argc = argc;
    m_argv = argv;

    if (!ParseCommandLine(commandLine))
        return m_startupExitCode;

    return -1; // continue app-specific boot
}

bool GameBase::InitializeEngineCore()
{
    SCOPED_PERF_TIMER(Core, "Startup engine core");
    OnPreEngineInit();

    GUseFileBanks = true;
    ConfigureBankMerge();

    Glob_Init();
    OnGlobInitialized();

    InitMan();
    OnManagersInit();

    Poseidon::Foundation::InitFPU();
    return true;
}
