#pragma once
#ifdef ENABLE_NEURO

#include <deque>
#include <string>
#include <mutex>
#include <vector>

// Singleton ring buffer that captures every add_new_message() call from
// MessageManager.  Feed these recent events to the LLM context each turn.
class MessageObserver
{
  public:
    static MessageObserver& instance()
    {
        static MessageObserver obs;
        return obs;
    }

    void on_message(const std::string& text);
    std::vector<std::string> get_recent(size_t n) const;
    void clear();

  private:
    static constexpr size_t RING_SIZE = 50;
    mutable std::mutex mtx_;
    std::deque<std::string> buffer_;
};

#endif // ENABLE_NEURO
