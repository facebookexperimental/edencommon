/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "eden/common/utils/ProcessInfo.h"

#include <folly/portability/GTest.h>
#include <folly/portability/Unistd.h>
#include <sys/types.h>

#ifndef _WIN32
#include <pwd.h>
#endif

namespace facebook::eden {

class ProcessInfoTest : public ::testing::Test {};
#ifndef _WIN32
#ifndef __APPLE__

TEST_F(ProcessInfoTest, readUserInfoForCurrentProcess) {
  auto userInfo = readUserInfo(getpid(), ReadUserInfoConfig{});
  ASSERT_TRUE(userInfo.has_value());

  const auto uid = getuid();
  EXPECT_EQ(userInfo->ruid, uid);

  if (const auto* account = getpwuid(uid)) {
    EXPECT_EQ(userInfo->getRealUsername(), account->pw_name);
  }
}

TEST_F(ProcessInfoTest, readUserInfoForNonExistentProcess) {
  // Use a very large PID that's unlikely to exist
  pid_t nonExistentPid = 999999999;

  // When reading a non-existent process, the function should return
  // a UserInfo with default values
  auto userInfo = readUserInfo(nonExistentPid, ReadUserInfoConfig());

  EXPECT_FALSE(userInfo.has_value());
}

TEST_F(ProcessInfoTest, testUidToUsername) {
  const auto uid = getuid();
  if (const auto* account = getpwuid(uid)) {
    EXPECT_EQ(ProcessUserInfo::uidToUsername(uid), account->pw_name);
  }
}

#endif
#endif

} // namespace facebook::eden
