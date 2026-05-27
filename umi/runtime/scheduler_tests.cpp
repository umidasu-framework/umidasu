#include <gmock/gmock-matchers.h>
#include <gtest/gtest.h>
#include <umi/runtime/co.hpp>
#include <umi/runtime/scheduler.hpp>
#include <vector>

using namespace umi;

struct PickingCase {
    std::vector<Co<void>> tasks;
};

std::vector<PickingCase> GenerateDataset() {

}
