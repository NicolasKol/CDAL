// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "discovery.hpp"
#include "model.hpp"
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace bsx::overlay;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
int main() {
    try {
        CreationBoundary boundary;
        int object = 7, other = 8; int* output = nullptr;
        unsigned calls = 0, observations = 0; uint64_t captured = 0;
        bool observation_passive = false;
        const auto observe = [&](int* value) {
            ++observations; captured = boundary.stamp();
            boundary.frame(); observation_passive = value == &object && !boundary.may_inspect(captured);
        };
        CHECK(forward_creation(boundary, &output, [&] { ++calls; output = &object; return S_OK; }, observe) == S_OK);
        CHECK(output == &object && calls == 1 && observations == 1 && observation_passive);
        CHECK(!boundary.may_inspect(captured));
        boundary.frame(); CHECK(boundary.may_inspect(captured));
        // Preserve even a failure's output exactly; do not fabricate null/success.
        CHECK(forward_creation(boundary, &output, [&] { ++calls; output = &other; return E_FAIL; }, observe) == E_FAIL);
        CHECK(output == &other && calls == 2 && observations == 1);
        CHECK(forward_creation(boundary, &output, [&] { ++calls; output = nullptr; return S_OK; }, observe) == S_OK);
        CHECK(!output && observations == 1);
        CHECK(forward_creation<int>(boundary, nullptr, [&] { ++calls; return E_INVALIDARG; }, observe) == E_INVALIDARG);
        // Optional observation exceptions cannot escape or rewrite the result.
        CHECK(forward_creation(boundary, &output, [&] { ++calls; output = &object; return S_FALSE; },
            [](int*) { throw std::runtime_error("fake observer fault"); }) == S_FALSE);
        CHECK(output == &object && calls == 5);
        CHECK(forward_creation<int>(boundary, nullptr, [] { return S_OK; }, observe) == S_OK);
        CHECK(forward_creation(boundary, reinterpret_cast<int**>(1), [] { return E_FAIL; }, observe) == E_FAIL);
        CHECK(observations == 1); // never inspect a failed call's output slot
        bool native_threw = false;
        try { forward_creation(boundary, &output, []() -> HRESULT { throw std::runtime_error("native"); }, observe); }
        catch (const std::runtime_error&) { native_threw = true; }
        CHECK(native_threw && observations == 1);

        // Race reproducer: creation is blocked on one thread while FRAME and
        // discovery run on another. Neither an active call nor its return alone
        // authorizes inspection; a subsequent FRAME is required.
        std::promise<void> entered, release;
        auto released = release.get_future(); auto waiting = entered.get_future();
        const auto before = boundary.stamp();
        std::thread creator([&] {
            forward_creation(boundary, &output, [&] {
                entered.set_value(); released.wait(); output = &object; return S_OK;
            }, [&](int*) { captured = boundary.stamp(); });
        });
        waiting.wait(); boundary.frame();
        const bool stayed_passive = boundary.stamp() == before && !boundary.may_inspect(before);
        release.set_value(); creator.join();
        CHECK(stayed_passive && output == &object && !boundary.may_inspect(captured));
        boundary.frame(); CHECK(boundary.may_inspect(captured));
        {
            CreationBoundary::Scope outer(boundary);
            { CreationBoundary::Scope inner(boundary); boundary.frame(); }
            CHECK(!boundary.may_inspect(captured));
        }
        CHECK(boundary.may_inspect(captured));

        QueueWitnesses queues;
        CHECK(queues.capture(1, 11) && queues.capture(2, 11));
        CHECK(!queues.select(1)); // creation/later FRAME alone cannot start GPU UI
        queues.presented(2); CHECK(!queues.select(1) && queues.select(2) == 11);
        queues.presented(1); CHECK(queues.select(1) == 11);
        CHECK(queues.capture(1, 22) && !queues.select(1));
        queues.presented(2); CHECK(!queues.select(1));
        queues.presented(1); CHECK(queues.select(1) == 22);
        CHECK(!GetModuleHandleW(L"d3d12.dll") && !GetModuleHandleW(L"D3D12Core.dll"));
        std::cout << "PASS discovery: unchanged results, retained outputs, observer faults, concurrent creation/FRAME, exact queue/Present\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
