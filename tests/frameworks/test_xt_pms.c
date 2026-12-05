/**
 * @file test_xt_pms.c
 *
 * Unit tests for PMS: scanning a real package tree, native registration,
 * lookup, enable persistence and safe file reads. Headless, no LVGL.
 */

#include "xt_unittest.h"

#include "xt_pms.h"
#include "xt_pkg.h"
#include "xt_runtime.h"
#include "xt_feature.h"
#include "xt_native_runtime.h"
#include "xt_json_runtime.h"
#include "hal/hal_storage.h"

#include "xt_fakes.h"

#include <string.h>

#define TEST_APP_ROOT "examples/apps"

void setUp(void)
{
    xt_pms_deinit();
    xt_runtime_reset();
    xt_feature_reset();

    /* Runtimes and feature needed so scanned packages validate as launchable. */
    TEST_ASSERT_TRUE(xt_native_runtime_register());
    TEST_ASSERT_TRUE(xt_json_runtime_register());
    TEST_ASSERT_TRUE(xt_fakes_register_calllog_feature());

    TEST_ASSERT_TRUE(xt_pms_init(TEST_APP_ROOT));
}

void tearDown(void)
{
    xt_pms_deinit();
}

/*--- scanning ---*/

void test_scan_registers_disk_package(void)
{
    TEST_ASSERT_EQUAL_INT(1, (int)xt_pms_scan());        /* calllog only on disk */
    const xt_pkg_t * pkg = xt_pms_find("com.xt.calllog");
    TEST_ASSERT_NOT_NULL(pkg);
    TEST_ASSERT_EQUAL_STRING("JSON", xt_pkg_app_type(pkg));
    TEST_ASSERT_TRUE(xt_pkg_launchable(pkg));
}

void test_find_unknown_is_null(void)
{
    xt_pms_scan();
    TEST_ASSERT_NULL(xt_pms_find("com.xt.nope"));
}

/*--- native registration ---*/

void test_native_registration_is_home(void)
{
    TEST_ASSERT_TRUE(xt_pms_register_native("com.xt.launcher", "Launcher", "NATIVE", true));
    TEST_ASSERT_EQUAL_INT(2, (int)xt_pms_scan());        /* native kept + calllog */

    const xt_pkg_t * launcher = xt_pms_find("com.xt.launcher");
    TEST_ASSERT_NOT_NULL(launcher);
    TEST_ASSERT_TRUE(xt_pkg_is_home(launcher));
    TEST_ASSERT_EQUAL_STRING("NATIVE", xt_pkg_app_type(launcher));
    TEST_ASSERT_TRUE(xt_pkg_launchable(launcher));

    TEST_ASSERT_TRUE(xt_pms_home() == launcher);
}

void test_scan_preserves_native_entry(void)
{
    TEST_ASSERT_TRUE(xt_pms_register_native("com.xt.launcher", "Launcher", "NATIVE", true));
    xt_pms_scan();
    xt_pms_scan();                                       /* idempotent */
    TEST_ASSERT_NOT_NULL(xt_pms_find("com.xt.launcher"));
}

/*--- enable flag across rescan ---*/

void test_set_enabled_survives_rescan(void)
{
    xt_pms_scan();
    TEST_ASSERT_TRUE(xt_pms_set_enabled("com.xt.calllog", false));
    xt_pms_scan();
    const xt_pkg_t * pkg = xt_pms_find("com.xt.calllog");
    TEST_ASSERT_NOT_NULL(pkg);
    TEST_ASSERT_FALSE(xt_pkg_enabled(pkg));
}

/*--- safe reads ---*/

void test_read_page_returns_bytes(void)
{
    xt_pms_scan();
    const xt_pkg_t * pkg = xt_pms_find("com.xt.calllog");
    TEST_ASSERT_NOT_NULL(pkg);

    char buf[4096];
    size_t len = 0;
    TEST_ASSERT_EQUAL_INT(XT_PKG_OK, xt_pkg_read(pkg, "pages/main/index.json", buf, sizeof(buf), &len));
    TEST_ASSERT_TRUE(len > 0);
    TEST_ASSERT_TRUE(xt_pkg_exists(pkg, "manifest.json"));
}

void test_read_rejects_parent_traversal(void)
{
    xt_pms_scan();
    const xt_pkg_t * pkg = xt_pms_find("com.xt.calllog");
    TEST_ASSERT_NOT_NULL(pkg);

    char buf[256];
    size_t len = 0;
    TEST_ASSERT_TRUE(xt_pkg_read(pkg, "../../etc/passwd", buf, sizeof(buf), &len) != XT_PKG_OK);
    TEST_ASSERT_TRUE(xt_pkg_read(pkg, "/etc/passwd", buf, sizeof(buf), &len) != XT_PKG_OK);
}

int main(void)
{
    extern void hal_storage_linux_init(void);
    hal_storage_linux_init();

    UNITY_BEGIN();
    RUN_TEST(test_scan_registers_disk_package);
    RUN_TEST(test_find_unknown_is_null);
    RUN_TEST(test_native_registration_is_home);
    RUN_TEST(test_scan_preserves_native_entry);
    RUN_TEST(test_set_enabled_survives_rescan);
    RUN_TEST(test_read_page_returns_bytes);
    RUN_TEST(test_read_rejects_parent_traversal);
    return UNITY_END();
}