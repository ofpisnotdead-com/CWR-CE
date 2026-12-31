#pragma once

#include <functional>

namespace Poseidon
{

class ConfigEvaluationScope
{
    static thread_local ConfigEvaluationScope* _current;
    ConfigEvaluationScope* _previous;
    std::function<void()> _beforeEvaluation;
    bool _evaluated = false;

  public:
    explicit ConfigEvaluationScope(std::function<void()> beforeEvaluation);
    ~ConfigEvaluationScope();
    ConfigEvaluationScope(const ConfigEvaluationScope&) = delete;
    ConfigEvaluationScope& operator=(const ConfigEvaluationScope&) = delete;

    bool Evaluated() const { return _evaluated; }
    static void Record();
};

} // namespace Poseidon
