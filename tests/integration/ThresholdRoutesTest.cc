// Managing thresholds over REST. Requires a real PostgreSQL instance, see TestDb.h.
#include "TestDb.h"
#include "db/MigrationRunner.h"
#include "rest_api/controllers/ThresholdsController.h"
#include "util/Errors.h"
#include <gtest/gtest.h>

class ThresholdRoutesTest : public ::testing::Test {
protected:
    struct Answer {
        drogon::HttpStatusCode code{};
        Json::Value body;
    };

    void SetUp() override {
        if (!zion::test::have_test_db()) GTEST_SKIP() << "ZION_TEST_DB_HOST not set";
        zion::test::connect_empty_db();
        zion::db::MigrationRunner{ZION_MIGRATIONS_DIR}.run();
    }

    template <class Call>
    static Answer send(const Json::Value& body, Call call) {
        Answer out;
        call(drogon::HttpRequest::newHttpJsonRequest(body),
             [&out](const drogon::HttpResponsePtr& r) {
                 out.code = r->getStatusCode();
                 if (r->getJsonObject()) out.body = *r->getJsonObject();
             });
        return out;
    }

    Answer create(const Json::Value& body) {
        return send(body, [this](const auto& req, auto&& cb) { api.create(req, std::move(cb)); });
    }

    static Json::Value rule() {
        Json::Value r;
        r["module_id"] = "gpio";
        r["test_id"] = "t";
        r["metric_key"] = "volts";
        r["op"] = "GT";
        r["value"]["type"] = "double";
        r["value"]["value"] = 3.6;
        return r;
    }

    zion::ThresholdService service;
    zion::rest::ThresholdsController api{service};
};

TEST_F(ThresholdRoutesTest, CreateReadChangeDelete) {
    const auto made = create(rule());
    ASSERT_EQ(made.code, drogon::k201Created);
    const auto id = made.body["id"].asString();
    EXPECT_EQ(made.body["metric_key"].asString(), "volts");
    EXPECT_DOUBLE_EQ(made.body["value"]["value"].asDouble(), 3.6);
    EXPECT_EQ(create(rule()).code, drogon::k409Conflict);

    const auto list = send({}, [this](const auto& req, auto&& cb) {
        api.list(req, std::move(cb));
    });
    ASSERT_EQ(list.body["thresholds"].size(), 1u);

    Json::Value change;
    change["op"] = "LE";
    const auto changed = send(change, [&](const auto& req, auto&& cb) {
        api.update(req, std::move(cb), id);
    });
    ASSERT_EQ(changed.code, drogon::k200OK);
    EXPECT_EQ(changed.body["op"].asString(), "LE");
    EXPECT_EQ(changed.body["test_id"].asString(), "t");

    const auto got = send({}, [&](const auto& req, auto&& cb) { api.get(req, std::move(cb), id); });
    EXPECT_EQ(got.body["op"].asString(), "LE");

    const auto remove = [&](const auto& req, auto&& cb) { api.remove(req, std::move(cb), id); };
    EXPECT_EQ(send({}, remove).code, drogon::k200OK);
    EXPECT_THROW(send({}, remove), zion::NotFoundError);
    EXPECT_THROW(service.get_rule(id), zion::NotFoundError);
}

TEST_F(ThresholdRoutesTest, RefusesARuleThatCannotBeChecked) {
    const auto refused = [this](const char* key, const Json::Value& value) {
        auto r = rule();
        r[key] = value;
        return create(r).code;
    };
    EXPECT_EQ(refused("module_id", ""), drogon::k422UnprocessableEntity);
    EXPECT_EQ(refused("test_id", 5), drogon::k422UnprocessableEntity);
    EXPECT_EQ(refused("metric_key", Json::nullValue), drogon::k422UnprocessableEntity);
    EXPECT_EQ(refused("op", ">"), drogon::k422UnprocessableEntity);
    EXPECT_EQ(refused("value", 3.6), drogon::k422UnprocessableEntity);

    Json::Value text;
    text["type"] = "string";
    text["value"] = "on";
    EXPECT_EQ(refused("value", text), drogon::k422UnprocessableEntity);  // GT needs a number
    text["type"] = "double";
    EXPECT_EQ(refused("value", text), drogon::k422UnprocessableEntity);  // not a double

    auto equal = rule();
    equal["op"] = "EQ";
    equal["value"]["type"] = "string";
    equal["value"]["value"] = "on";
    EXPECT_EQ(create(equal).code, drogon::k201Created);
}
