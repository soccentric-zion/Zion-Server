// GET /api/v1/notifications returns the stored notifications.
// Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/NotificationsController.h"
#include <gtest/gtest.h>
#include <json/json.h>

TEST(NotificationsTest, List) {
    if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
    zion::test::connect_empty_db();
    zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    zion::NotificationRepository{}.create("run.completed", "{}");

    zion::NotificationService svc{zion::SmtpSettings{}};
    zion::rest::NotificationsController api{svc};
    drogon::HttpResponsePtr resp;
    api.list(drogon::HttpRequest::newHttpRequest(),
             [&resp](const drogon::HttpResponsePtr& r) { resp = r; });
    ASSERT_TRUE(resp);
    const auto items = (*resp->getJsonObject())["notifications"];
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0]["kind"].asString(), "run.completed");
}
