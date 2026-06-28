#include <gtest/gtest.h>

/**
 * @brief Global test suite bootstrap entry point.
 *        Initializes the local GoogleTest framework and launches registered sweeps.
 */
int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}