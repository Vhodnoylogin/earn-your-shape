#pragma once
namespace lp::test::scheduling {
void temporaryFormSuspensionRetainsHistory();
void unresolvedScopeRetainsActiveClockAndHonorsOff();
void restoredCalendarJitterDoesNotStarveReceipts();
void pendingReceiptDoesNotMoveDurableOffCutoff();
} // namespace lp::test::scheduling
