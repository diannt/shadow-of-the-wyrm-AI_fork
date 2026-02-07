#include "MessageObserver.hpp"
#ifdef ENABLE_NEURO

void MessageObserver::on_message(const std::string& text)
{
    std::lock_guard<std::mutex> lock(mtx_);
    buffer_.push_back(text);
    if (buffer_.size() > RING_SIZE) {
        buffer_.pop_front();
    }
}

std::vector<std::string> MessageObserver::get_recent(size_t n) const
{
    std::lock_guard<std::mutex> lock(mtx_);
    std::vector<std::string> result;
    size_t start = (buffer_.size() > n) ? buffer_.size() - n : 0;
    for (size_t i = start; i < buffer_.size(); ++i) {
        result.push_back(buffer_[i]);
    }
    return result;
}

void MessageObserver::clear()
{
    std::lock_guard<std::mutex> lock(mtx_);
    buffer_.clear();
}

#endif // ENABLE_NEURO
