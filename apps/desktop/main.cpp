#include "MainWindow.hpp"

#include "colorcore/diagnostics/HardwareInfo.hpp"
#include "colorcore/diagnostics/Logger.hpp"

#include <QApplication>
#include <QtGlobal>

#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

namespace {

void terminateHandler() {
    std::cerr << "level=\"error\" event=\"terminate_handler\"";
    if (const std::exception_ptr exception = std::current_exception()) {
        try {
            std::rethrow_exception(exception);
        } catch (const std::exception& caught) {
            std::cerr << " message=\"" << caught.what() << '"';
        } catch (...) {
            std::cerr << " message=\"unknown exception\"";
        }
    } else {
        std::cerr << " message=\"terminate without active exception\"";
    }
    std::cerr << '\n';
    std::abort();
}

} // namespace

int main(int argc, char* argv[]) {
    std::set_terminate(terminateHandler);
    colorcore::diagnostics::Logger logger(std::cerr);

    try {
        QApplication application(argc, argv);
        QApplication::setApplicationName(QStringLiteral("ColorCore"));
        QApplication::setOrganizationName(QStringLiteral("ColorCore"));

        const auto hardware = colorcore::diagnostics::collectHardwareInfo();
        const auto dependencies = colorcore::diagnostics::collectDependencyVersions();
        const std::string sse41 = hardware.cpuFeatures.supportsSSE41() ? "true" : "false";
        const std::string avx2 = hardware.cpuFeatures.supportsAVX2() ? "true" : "false";
        logger.info("application_start", {{"qt", QT_VERSION_STR},
                                          {"opencv", dependencies.opencv},
                                          {"ffmpeg", dependencies.ffmpeg},
                                          {"os", hardware.operatingSystem},
                                          {"compiler", hardware.compiler},
                                          {"cpu", hardware.cpuBrand},
                                          {"logical_cores", std::to_string(hardware.logicalCoreCount)},
                                          {"sse41", sse41},
                                          {"avx2", avx2}});
        MainWindow window(logger);
        window.show();

        const int exitCode = application.exec();
        logger.info("application_exit", {{"exit_code", std::to_string(exitCode)}});
        return exitCode;
    } catch (const std::exception& exception) {
        logger.error("unhandled_exception", {{"message", exception.what()}});
        return 1;
    } catch (...) {
        logger.error("unhandled_unknown_exception");
        return 1;
    }
}
