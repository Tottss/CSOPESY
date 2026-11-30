#pragma once
#include <memory>
#include <string>
#include <vector>

#include "Config.h"
#include "Scheduler.h"

namespace csopesy {

class Console {
public:
    int run();

private:
    void printBanner() const;
    void doInitialize();
    void handleScreen(const std::vector<std::string>& args);
    void attach(const std::shared_ptr<Process>& p);
    void doReportUtil();

    bool initialized_ = false;
    Config cfg_;
    std::unique_ptr<Scheduler> sched_;
};

} // namespace csopesy
