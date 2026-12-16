/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <eden/common/utils/FaultInjector.h>

#include <cstdlib>

#include <folly/CancellationToken.h>
#include <folly/coro/BlockingWait.h>
#include <folly/logging/LogCategory.h>
#include <folly/logging/LogLevel.h>
#include <folly/logging/LoggerDB.h>
#include <folly/portability/GTest.h>
#include <folly/stop_watch.h>
#include <folly/testing/TestUtils.h>

using namespace facebook::eden;
using namespace std::chrono_literals;

TEST(FaultInjector, matching) {
  FaultInjector fi(true);
  fi.injectError("mount", "/mnt/.*", std::invalid_argument("mnt"));
  fi.injectError("mount", "/home/user/myrepo", std::runtime_error("myrepo"), 1);
  fi.injectError("mount", ".*", std::runtime_error("catchall"));

  EXPECT_THROW_RE(
      fi.check("mount", "/home/johndoe/somerepo"),
      std::runtime_error,
      "catchall");
  // The /home/user/myrepo check only matches once, so a second call to it will
  // fall through to the catch-all pattern.
  EXPECT_THROW_RE(
      fi.check("mount", "/home/user/myrepo"), std::runtime_error, "myrepo");
  EXPECT_THROW_RE(
      fi.check("mount", "/home/user/myrepo"), std::runtime_error, "catchall");

  // Test checkAsync()
  auto future = fi.checkAsync("mount", "/mnt/test");
  EXPECT_THROW_RE(std::move(future).get(10ms), std::invalid_argument, "mnt");

  // removeFault()
  EXPECT_FALSE(fi.removeFault("mount", "notdefined"));
  EXPECT_TRUE(fi.removeFault("mount", ".*"));
  EXPECT_FALSE(fi.removeFault("mount", ".*"));
  fi.check("mount", "/a/b/c");
  fi.checkAsync("mount", "/a/b/c").get();

  // Test a key class with no errors defined
  fi.check("fetch_blob", "12345678");

  // Inject an error for the key class.
  // Test a matching value and non-matching value.
  fi.injectError("fetch_blob", "12345678", std::runtime_error("fetch_blob"));
  EXPECT_THROW_RE(
      fi.check("fetch_blob", "12345678"), std::runtime_error, "fetch_blob");
  fi.check("fetch_blob", "1234567890");
  fi.check("fetch_blob", "abc");
  fi.checkAsync("fetch_blob", "abc").get();

  // Remove the only fault defined for the fetch_blob class
  EXPECT_TRUE(fi.removeFault("fetch_blob", "12345678"));
  fi.check("fetch_blob", "12345678");
}

TEST(FaultInjector, blocking) {
  FaultInjector fi(true);
  fi.injectBlock("mount", ".*");

  auto future1 = fi.checkAsync("mount", "/x/y/z");
  EXPECT_FALSE(future1.isReady());
  auto future2 = fi.checkAsync("mount", "/a/b/c");
  EXPECT_FALSE(future1.isReady());

  // Unblock both matches
  auto countUnblocked = fi.unblock("mount", ".*");
  EXPECT_EQ(2, countUnblocked);
  ASSERT_NE(future1.isReady(), detail::kImmediateFutureAlwaysDefer);
  ASSERT_NE(future2.isReady(), detail::kImmediateFutureAlwaysDefer);
  std::move(future1).get();
  std::move(future2).get();

  future1 = fi.checkAsync("mount", "/x/y/z");
  EXPECT_FALSE(future1.isReady());
  future2 = fi.checkAsync("mount", "/a/b/c");
  EXPECT_FALSE(future2.isReady());

  // Unblock just one call with an error
  countUnblocked =
      fi.unblockWithError("mount", "/a/.*", std::runtime_error("paper jam"));
  EXPECT_EQ(1, countUnblocked);
  EXPECT_FALSE(future1.isReady());
  ASSERT_NE(future2.isReady(), detail::kImmediateFutureAlwaysDefer);
  EXPECT_THROW_RE(std::move(future2).get(), std::runtime_error, "paper jam");

  // Unblock the other call
  countUnblocked = fi.unblock("mount", "/x/y/z");
  EXPECT_EQ(1, countUnblocked);
  ASSERT_NE(future1.isReady(), detail::kImmediateFutureAlwaysDefer);
  std::move(future1).get();
  EXPECT_EQ(0, fi.unblockAll());

  future1 = fi.checkAsync("mount", "/x/y/z");
  EXPECT_FALSE(future1.isReady());
  future2 = fi.checkAsync("mount", "/a/b/c");
  EXPECT_FALSE(future1.isReady());

  countUnblocked = fi.unblockAllWithError(std::domain_error("test"));
  EXPECT_EQ(2, countUnblocked);
  ASSERT_NE(future1.isReady(), detail::kImmediateFutureAlwaysDefer);
  ASSERT_NE(future2.isReady(), detail::kImmediateFutureAlwaysDefer);
  EXPECT_THROW_RE(std::move(future1).get(), std::domain_error, "test");
  EXPECT_THROW_RE(std::move(future2).get(), std::domain_error, "test");
}

TEST(FaultInjector, checkpointTriggeredUnblock) {
  FaultInjector fi(true);
  fi.injectBlock("request", ".*");

  auto first = fi.checkAsync("request", "first");
  auto second = fi.checkAsync("request", "second");
  ASSERT_FALSE(first.isReady());
  ASSERT_FALSE(second.isReady());

  fi.injectUnblock("shutdown_phase", "release_first", "request", "first", 1);
  fi.check("shutdown_phase", "not_selected");
  EXPECT_FALSE(first.isReady());
  EXPECT_FALSE(second.isReady());

  fi.check("shutdown_phase", "release_first");
  ASSERT_NE(first.isReady(), detail::kImmediateFutureAlwaysDefer);
  EXPECT_FALSE(second.isReady());
  std::move(first).get();

  fi.check("shutdown_phase", "release_first");
  EXPECT_FALSE(second.isReady());
  EXPECT_EQ(1, fi.unblock("request", "second"));
  ASSERT_NE(second.isReady(), detail::kImmediateFutureAlwaysDefer);
  std::move(second).get();
}

TEST(FaultInjector, unblockRejectsAnInvalidTargetRegexAtInjection) {
  FaultInjector fi(true);
  EXPECT_THROW(
      fi.injectUnblock("shutdown_phase", ".*", "request", "("),
      boost::regex_error);
  fi.check("shutdown_phase", "any");
}

TEST(FaultInjector, delay) {
  FaultInjector fi(true);
  fi.injectDelay("mount", ".*", 20ms);
  fi.injectDelayedError("error", ".*", 20ms, std::runtime_error("slowfail"));

  folly::stop_watch<> sw;
  fi.check("mount", "/test");
  EXPECT_GE(sw.elapsed(), 20ms);

  sw.reset();
  fi.checkAsync("mount", "/mnt").get();
  EXPECT_GE(sw.elapsed(), 20ms);

  sw.reset();
  EXPECT_THROW_RE(fi.check("error", "abc"), std::runtime_error, "slowfail");
  EXPECT_GE(sw.elapsed(), 20ms);

  sw.reset();
  auto future = fi.checkAsync("error", "xyz");
  EXPECT_THROW_RE(std::move(future).get(), std::runtime_error, "slowfail");
  EXPECT_GE(sw.elapsed(), 20ms);
}

TEST(FaultInjector, killExitsImmediately) {
  EXPECT_EXIT(
      {
        FaultInjector fi(true);
        fi.injectKill("mount", ".*");
        fi.check("mount", "/test");
      },
      ::testing::ExitedWithCode(EXIT_FAILURE),
      "");
}

TEST(FaultInjector, noop) {
  FaultInjector fi(true);
  fi.injectNoop("mount", "/a/b/c");
  fi.injectNoop("mount", ".*", 2);
  fi.injectNoop("mount", "/x/y/z");
  fi.injectError("mount", ".*", std::runtime_error("fail"));

  // The first two calls to anything other than "/a/b/c" should trigger the
  // first no-op, which then expires.
  fi.check("mount", "/a/b/c");
  fi.check("mount", "/x/y/z");
  fi.check("mount", "/mnt/test");
  // The next call to something other than /a/b/c or /x/y/z should fail now
  EXPECT_THROW_RE(fi.check("mount", "/foo/bar"), std::runtime_error, "fail");
  // /a/b/c and /x/y/z still have no-op checks
  fi.check("mount", "/x/y/z");
  fi.check("mount", "/a/b/c");
  EXPECT_THROW_RE(fi.check("mount", "/test/test"), std::runtime_error, "fail");
}

TEST(FaultInjector, joinedKey) {
  FaultInjector fi(true);
  fi.check("my_fault", "foo", "bar");
  fi.checkAsync("my_fault", "foo", "bar").get();

  fi.injectError("my_fault", "foo, bar", std::logic_error("1 + 1 = 3"));
  EXPECT_THROW_RE(
      fi.check("my_fault", "foo", "bar"), std::logic_error, R"(1 \+ 1 = 3)");
  auto future = fi.checkAsync("my_fault", "foo", "bar");
  EXPECT_THROW_RE(std::move(future).get(), std::logic_error, R"(1 \+ 1 = 3)");
  fi.check("my_fault", "foo", "baz");
  fi.checkAsync("my_fault", "foo", "baz").get();
  fi.check("my_fault", "bar", "foo");
}

TEST(FaultInjector, getBlockedFaults) {
  FaultInjector fi(true);
  fi.injectBlock("mount", ".*");

  auto future1 = fi.checkAsync("mount", "/x/y/z");
  EXPECT_FALSE(future1.isReady());

  auto inspectRes = fi.getBlockedFaults("mount");
  EXPECT_EQ(1, inspectRes.size());

  fi.unblock("mount", ".*");
  ASSERT_NE(future1.isReady(), detail::kImmediateFutureAlwaysDefer);

  inspectRes = fi.getBlockedFaults("mount");
  EXPECT_EQ(0, inspectRes.size());
}

TEST(FaultInjector, disabledFaultInjector) {
  FaultInjector fi(false);

  EXPECT_THROW_RE(fi.injectBlock("mount", ".*");
                  , std::runtime_error, "fault injection is disabled");

  auto inspectRes = fi.getBlockedFaults("mount");
  EXPECT_EQ(0, inspectRes.size());
}

TEST(FaultInjector, getBlockedFaultsWhenErrorInjected) {
  FaultInjector fi(true);
  fi.injectError("mount", ".*", std::runtime_error("fail"));
  auto future = fi.checkAsync("mount", "/x/y/z");

  EXPECT_THROW_RE(std::move(future).get(), std::runtime_error, "fail");
  auto inspectRes = fi.getBlockedFaults("mount");
  EXPECT_EQ(0, inspectRes.size());
}

TEST(FaultInjector, waitUntilBlocked) {
  FaultInjector faultInjector(true);

  // no faults injected yet, so waitUntilBlocked should return false and block
  // for the full timeout.
  auto before = std::chrono::steady_clock::now();
  EXPECT_FALSE(faultInjector.waitUntilBlocked("mount", 1s));
  EXPECT_LE(1s, std::chrono::steady_clock::now() - before);

  faultInjector.injectBlock("mount", ".*");

  SCOPE_EXIT {
    faultInjector.removeFault("mount", ".*");
    faultInjector.unblock("mount", ".*");
  };

  // fault injected, but nothing blocking on it yet, so waitUntilBlocked should
  // return false and block for the full timeout.
  before = std::chrono::steady_clock::now();
  EXPECT_FALSE(faultInjector.waitUntilBlocked("mount", 1s));
  EXPECT_LE(1s, std::chrono::steady_clock::now() - before);

  auto future1 = faultInjector.checkAsync("mount", "/x/y/z");
  EXPECT_FALSE(future1.isReady());

  // should see the blocked fault now.
  EXPECT_TRUE(faultInjector.waitUntilBlocked("mount", 1s));

  auto future2 = faultInjector.checkAsync("mount", "/a/b/c");
  EXPECT_FALSE(future2.isReady());

  // should be still return true with multiple faults blocked
  EXPECT_TRUE(faultInjector.waitUntilBlocked("mount", 1s));

  faultInjector.unblock("mount", "/a/b/c");
  ASSERT_NE(future2.isReady(), detail::kImmediateFutureAlwaysDefer);

  // should be still return true since one is still blocked
  EXPECT_TRUE(faultInjector.waitUntilBlocked("mount", 1s));

  faultInjector.unblock("mount", ".*");
  ASSERT_NE(future1.isReady(), detail::kImmediateFutureAlwaysDefer);

  // now that the faults has been unblocked waitUntilBlocked should return false
  // and block for the full timeout.
  before = std::chrono::steady_clock::now();
  EXPECT_FALSE(faultInjector.waitUntilBlocked("mount", 1s));
  EXPECT_LE(1s, std::chrono::steady_clock::now() - before);
}

namespace {
// pollCancellationToken logs the keys at DBG3.
class ScopedDbg3Logging {
 public:
  ScopedDbg3Logging() : oldLevel_{rootCategory_->getLevel()} {
    folly::LoggerDB::get().setLevel(rootCategory_, folly::LogLevel::DBG3);
  }
  ~ScopedDbg3Logging() {
    folly::LoggerDB::get().setLevel(rootCategory_, oldLevel_);
  }

 private:
  folly::LogCategory* rootCategory_{folly::LoggerDB::get().getCategory("")};
  folly::LogLevel oldLevel_;
};
} // namespace

TEST(FaultInjector, waitForCancelOrTimeoutAfterKeyIsDestroyed) {
  ScopedDbg3Logging logging;

  FaultInjector fi(true);
  fi.injectBlockWithCancel(
      std::string(64, 'c'), ".*", folly::CancellationToken{});

  folly::CancellationSource cancellation;
  // Both keys are heap allocated and are destroyed before the returned future
  // is waited on: the key class is a temporary, and the key value is built by
  // waitForCancelOrTimeout from these arguments.
  auto future = fi.waitForCancelOrTimeout(
      std::string(64, 'c'), cancellation.getToken(), std::string(64, 'k'), 1);
  cancellation.requestCancellation();
  EXPECT_THROW(std::move(future).get(10s), folly::OperationCancelled);
}

TEST(FaultInjector, checkAsyncBlockWithCancelAfterKeyIsDestroyed) {
  ScopedDbg3Logging logging;

  FaultInjector fi(true);
  fi.injectBlockWithCancel("cls", ".*", folly::CancellationToken{}, 10ms);
  // checkAsync builds a heap-allocated key from these arguments and destroys
  // it when it returns.
  auto future = fi.checkAsync("cls", std::string(64, 'k'), 1);
  EXPECT_THROW_RE(
      std::move(future).get(10s),
      std::runtime_error,
      "BlockWithCancel timeout");
}

TEST(FaultInjector, coCheckAsyncBlockWithCancelTimesOut) {
  FaultInjector fi(true);
  fi.injectBlockWithCancel("cls", ".*", folly::CancellationToken{}, 1ms);
  EXPECT_THROW_RE(
      folly::coro::blockingWait(
          fi.co_checkAsync("cls", std::string(64, 'k'), 1)),
      std::runtime_error,
      "BlockWithCancel timeout");
}
