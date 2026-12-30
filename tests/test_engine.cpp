#include "engine/core/test/test.h"
#include "engine/logging/logger.h"
#include "engine/memory/arena.h"
#include "engine/threading/thread_pool.h"
#include "engine/events/event_bus.h"
#include "engine/timing/clock.h"

#include <cstdio>
#include <atomic>
#include <fstream>

using namespace obsidian;

OBS_TEST(logging_threshold) {
    auto& l = log::Logger::instance();
    l.set_level(log::Level::Warn);
    OBS_CHECK(l.emit(log::Level::Error, "boom") == true);
    OBS_CHECK(l.emit(log::Level::Info, "quiet") == false);
    // restore
    l.set_level(log::Level::Info);
}

OBS_TEST(logging_file_sink) {
    auto& l = log::Logger::instance();
    std::string path = "/tmp/obsidian_log_test.txt";
    std::remove(path.c_str());
    l.set_file_sink(path);
    l.emit(log::Level::Info, "hello-from-test");
    l.flush();
    std::ifstream in(path);
    std::string content((std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
    OBS_CHECK(content.find("hello-from-test") != std::string::npos);
    l.set_file_sink(""); // disable
}

OBS_TEST(memory_linear_arena) {
    mem::LinearArena a(1024);
    void* p1 = a.alloc(100);
    void* p2 = a.alloc(200, 16);
    OBS_CHECK(p1 != nullptr);
    OBS_CHECK(p2 != nullptr);
    OBS_CHECK((uintptr_t)p2 % 16 == 0); // alignment honored
    OBS_CHECK(a.used() >= 300);
    a.reset();
    OBS_CHECK_EQ(a.used(), 0u);
    // After reset we can allocate again.
    OBS_CHECK(a.alloc(500) != nullptr);
}

OBS_TEST(memory_pool_allocator) {
    mem::PoolAllocator<int> pool(4);
    OBS_CHECK_EQ(pool.available(), 4u);
    int* a = pool.allocate();
    int* b = pool.allocate();
    OBS_CHECK(a != nullptr && b != nullptr);
    OBS_CHECK_EQ(pool.available(), 2u);
    *a = 7; *b = 9;
    OBS_CHECK_EQ(*a, 7);
    pool.deallocate(a);
    OBS_CHECK_EQ(pool.available(), 3u);
    int* c = pool.allocate();
    int* d = pool.allocate();
    int* e = pool.allocate();
    OBS_CHECK(c != nullptr && d != nullptr && e != nullptr);
    OBS_CHECK_EQ(pool.available(), 0u);
    // Out of capacity returns null.
    int* f = pool.allocate();
    OBS_CHECK(f == nullptr);
}

OBS_TEST(threadpool_submit_and_get) {
    threading::ThreadPool pool(4);
    auto f = pool.submit([]{ return 6 * 7; });
    OBS_CHECK_EQ(f.get(), 42);
}

OBS_TEST(threadpool_parallel_for) {
    threading::ThreadPool pool(4);
    const size_t N = 1000;
    std::vector<int> data(N, 0);
    pool.parallel_for(N, [&](size_t i){ data[i] = (int)(i * 2); });
    OBS_CHECK_EQ(data[0], 0);
    OBS_CHECK_EQ(data[500], 1000);
    OBS_CHECK_EQ(data[999], 1998);
}

OBS_TEST(threadpool_mpmc_queue) {
    threading::MPMCQueue<int> q(4);
    OBS_CHECK(q.try_push(1));
    OBS_CHECK(q.try_push(2));
    OBS_CHECK_EQ(q.size(), 2u);
    int v = 0;
    OBS_CHECK(q.try_pop(v));
    OBS_CHECK_EQ(v, 1);
}

OBS_TEST(events_publish_subscribe) {
    events::EventBus bus;
    struct MyEvent { int value; };
    std::atomic<int> got{0};
    auto conn = bus.subscribe<MyEvent>([&](const MyEvent& e){ got.store(e.value); });
    bus.publish(MyEvent{123});
    OBS_CHECK_EQ(got.load(), 123);
    conn->disconnect();
    bus.publish(MyEvent{456});
    OBS_CHECK_EQ(got.load(), 123); // unchanged after disconnect
}

OBS_TEST(frame_timer_fps_low) {
    timing::FrameTimer ft;
    // 200 smooth 16.6ms frames (~60 FPS) plus a few 100ms hitches.
    for (int i = 0; i < 200; ++i) ft.record_frame(0.0166);
    for (int i = 0; i < 5; ++i)  ft.record_frame(0.100);
    double low = ft.fps_1pct_low();
    // Ideal is 60 FPS; hitches must pull the 1% low well below that.
    OBS_CHECK(low > 0.0);
    OBS_CHECK(low < 60.0);
    // At least 5 of 205 frames are 0.1s -> 1% low is on the order of 10 FPS.
    OBS_CHECK_FLOAT_EQ(low, 10.0, 5.0);
}
