#include "LLMKeyboardController.hpp"
#ifdef ENABLE_NEURO

#include "ClassIdentifiers.hpp"

void LLMKeyboardController::enqueue_key(int key_code)
{
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        input_queue_.push(key_code);
    }
    queue_cv_.notify_one();
}

void LLMKeyboardController::enqueue_sequence(const std::vector<int>& keys)
{
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        for (int k : keys) {
            input_queue_.push(k);
        }
    }
    queue_cv_.notify_one();
}

bool LLMKeyboardController::has_pending() const
{
    std::lock_guard<std::mutex> lock(queue_mutex_);
    return !input_queue_.empty();
}

Controller* LLMKeyboardController::clone()
{
    // Queue state is not cloned; new controller starts empty.
    return new LLMKeyboardController();
}

std::pair<int, std::set<KeyModifierType>> LLMKeyboardController::read_char_as_int()
{
    std::unique_lock<std::mutex> lock(queue_mutex_);
    // Wait up to 5 s; if nothing arrives (e.g. confirmation prompt), default to 'y'.
    queue_cv_.wait_for(lock, std::chrono::seconds(5),
                       [this] { return !input_queue_.empty(); });
    if (input_queue_.empty()) {
        return {27, {}};  // ESC to exit sub-menus on timeout
    }
    int key = input_queue_.front();
    input_queue_.pop();
    return {key, {}};
}

std::pair<bool, int> LLMKeyboardController::read_char_as_int_nb()
{
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (input_queue_.empty()) return {false, -1};
    int key = input_queue_.front();
    input_queue_.pop();
    return {true, key};
}

int LLMKeyboardController::translate_kb_input(const int input,
                                               const std::set<KeyModifierType>&)
{
    return input;
}

ClassIdentifier LLMKeyboardController::internal_class_identifier() const
{
    return ClassIdentifier::CLASS_ID_LLM_KEYBOARD_CONTROLLER;
}

#endif // ENABLE_NEURO
