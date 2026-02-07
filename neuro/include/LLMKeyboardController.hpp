#pragma once
#ifdef ENABLE_NEURO

#include "NullKeyboardController.hpp"
#include <chrono>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <vector>

// Replaces CursesKeyboardController for the player when ENABLE_NEURO is active.
// Keys are enqueued by StreamerPersona::decide() before the game loop calls
// get_char_as_int(), so the blocking read immediately returns.
class LLMKeyboardController : public NullKeyboardController
{
  public:
    LLMKeyboardController() = default;
    virtual ~LLMKeyboardController() = default;

    // Push a single pre-translated ASCII key code.
    void enqueue_key(int key_code);

    // Push multiple keys (e.g. menu navigation sequences).
    void enqueue_sequence(const std::vector<int>& keys);

    // Check if queue has pending keys (non-blocking peek).
    bool has_pending() const;

    virtual Controller* clone() override;

  protected:
    // Blocks until a key is available, then pops and returns it.
    std::pair<int, std::set<KeyModifierType>> read_char_as_int() override;

    // Non-blocking: returns {true, key} if queue non-empty, else {false,-1}.
    std::pair<bool, int> read_char_as_int_nb() override;

    // Keys are already translated before enqueue; pass through unchanged.
    int translate_kb_input(const int input,
                           const std::set<KeyModifierType>& key_modifiers) override;

  private:
    ClassIdentifier internal_class_identifier() const override;

    mutable std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::queue<int> input_queue_;
};

#endif // ENABLE_NEURO
