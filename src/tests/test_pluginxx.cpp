/// cxx_pluginxx (插件框架共用库) 原生测试 —— 不依赖 Dart, 也不启动 musicxx 插件框架
///
/// 定位: 共用库被多个主程序使用, 它的执行模型 (能力登记/阶段链/合并、广播缓存与写权限)
/// 换实现时必须有自己的一套测试, 否则只能靠主程序的原生测试间接验证。
///
/// 覆盖:
/// - 接口表元信息 (版本门槛 / 基线字节数 / 追加成员判定 / 语义档位判定);
/// - 作用域引用校验;
/// - 能力登记表 (声明 / 多实现 / 阶段链 / 覆盖 / 注销 / 自省);
/// - 广播登记表 (缓存 / 发布权限 / 订阅即推 / 退订 / 自省);
/// - 广播订阅限频 (intervalMs / delay / drop / 订阅即推算第一条 / 退订取消补发)。
/// - 广播订阅句柄的幂等撤销入口。
/// - 界面内容注册表 (生成结果版本号 / 失败保留上一份正文)；
/// - 插件形态注册表 (接管预置形态的规则)。
///
/// 运行: musicxx_pluginxx_test (无参数; 由 tools/build_native.ps1 -RunTests 一起跑)

#include "pluginxx/api/abi.h"
#include "pluginxx/api/interface_meta.h"
#include "pluginxx/api/kinds.h"
#include "pluginxx/api/net.h"
#include "pluginxx/api/result.h"
#include "pluginxx/api/ui.h"
#include "pluginxx/host/broadcast_registry.h"
#include "pluginxx/host/capability_chain.h"
#include "pluginxx/host/capability_registry.h"
#include "pluginxx/host/ffi_bridge.h"
#include "pluginxx/host/kind_registry.h"
#include "pluginxx/host/ui_content.h"
// 事件订阅句柄的撤销入口是内联函数, 实现体在 runtime/instance_base.h
#include "pluginxx/runtime/instance_base.h"
// 生成物：能力 / 广播的 id 常量与已知声明表（定义源 tools/capabilities.def.json）
#include "musicxx/plugin/api/capability_ids.g.h"

#include <chrono>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

int g_failed = 0;
int g_checks = 0;

void check(bool ok, const char *what) {
  ++g_checks;
  if (!ok) {
    ++g_failed;
    std::printf("  [FAIL] %s\n", what);
  } else {
    std::printf("  [ ok ] %s\n", what);
  }
}

/// 能力启动回调 (只用于登记表测试, 不会被调用)
void *PLUGINXX_CALL fakeStart(void *, const PluginxxHost *, const PluginxxStringView *,
                              const PluginxxStringView *,
                              const PluginxxOperatorNotify *, PluginxxString *) {
  return nullptr;
}

/// 能力取消回调 (只用于登记表测试, 不会被调用)
void PLUGINXX_CALL fakeCancel(void *, void *) {}

/// 一个只带表头的空表 (表长不足以覆盖任何成员)
template<typename Interface>
Interface headerOnly() {
  Interface t{};
  t.version = 1;
  t.struct_size = 8;  // 只有 version + struct_size
  return t;
}

/* ==================== 作用域引用 ==================== */

void testScopeRef() {
  std::printf("\n-- 作用域引用\n");
  check(pluginxx_scope_ref_ok(nullptr) == 0, "空指针判为不可读");

  PluginxxScopeRef ref{};
  ref.struct_size = 0;
  check(pluginxx_scope_ref_ok(&ref) == 1, "struct_size = 0 视为旧的完整引用");

  ref.struct_size = 8;
  check(pluginxx_scope_ref_ok(&ref) == 0, "struct_size 不足基线判为不可读");

  ref.struct_size = static_cast<uint32_t>(sizeof(PluginxxScopeRef));
  check(pluginxx_scope_ref_ok(&ref) == 1, "完整 struct_size 判为可读");
}

/* ==================== 接口表元信息 ==================== */

template<typename Interface>
void checkInterfaceMeta(const char *name, int32_t version, int32_t minVersion,
                        uint32_t baseline) {
  char what[160];
  std::snprintf(what, sizeof(what), "%s: 最低版本不高于当前版本 (%d <= %d)",
                name, minVersion, version);
  check(minVersion <= version, what);

  std::snprintf(what, sizeof(what), "%s: 基线不少于表头 (%u >= 8)",
                name, baseline);
  check(baseline >= 8u, what);

  // InterfaceMeta 的特化必须与表头声明的常量一致, 否则判定门槛会和头文件说的不是一件事
  std::snprintf(what, sizeof(what), "%s: InterfaceMeta 的基线等于表头常量", name);
  check(pluginxx::InterfaceMeta<Interface>::baseline_size == baseline, what);

  std::snprintf(what, sizeof(what), "%s: InterfaceMeta 的最低版本等于表头常量", name);
  check(pluginxx::InterfaceMeta<Interface>::min_version == minVersion, what);

  // 追加成员是往表尾加的: 基线必须能落在表内
  std::snprintf(what, sizeof(what), "%s: 基线不超过完整表长 (%u <= %zu)",
                name, baseline, sizeof(Interface));
  check(baseline <= sizeof(Interface), what);
}

void testInterfaceMeta() {
  std::printf("\n-- 接口表元信息\n");
  checkInterfaceMeta<PluginxxBroadcastsInterface>("broadcasts",
                                                  PLUGINXX_INTERFACE_BROADCASTS_VERSION,
                                                  PLUGINXX_INTERFACE_BROADCASTS_MIN_VERSION,
                                                  PLUGINXX_INTERFACE_BROADCASTS_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxCapabilitiesInterface>(
                                                    "capabilities", PLUGINXX_INTERFACE_CAPABILITIES_VERSION,
                                                    PLUGINXX_INTERFACE_CAPABILITIES_MIN_VERSION,
                                                    PLUGINXX_INTERFACE_CAPABILITIES_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxSchedulerInterface>("scheduler",
                                                 PLUGINXX_INTERFACE_SCHEDULER_VERSION,
                                                 PLUGINXX_INTERFACE_SCHEDULER_MIN_VERSION,
                                                 PLUGINXX_INTERFACE_SCHEDULER_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxPluginsInterface>("plugins", PLUGINXX_INTERFACE_PLUGINS_VERSION,
                                               PLUGINXX_INTERFACE_PLUGINS_MIN_VERSION,
                                               PLUGINXX_INTERFACE_PLUGINS_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxConfigInterface>("config", PLUGINXX_INTERFACE_CONFIG_VERSION,
                                              PLUGINXX_INTERFACE_CONFIG_MIN_VERSION,
                                              PLUGINXX_INTERFACE_CONFIG_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxCancelInterface>("cancel", PLUGINXX_INTERFACE_CANCEL_VERSION,
                                              PLUGINXX_INTERFACE_CANCEL_MIN_VERSION,
                                              PLUGINXX_INTERFACE_CANCEL_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxJsonInterface>("json", PLUGINXX_INTERFACE_JSON_VERSION,
                                            PLUGINXX_INTERFACE_JSON_MIN_VERSION,
                                            PLUGINXX_INTERFACE_JSON_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxLogInterface>("log", PLUGINXX_INTERFACE_LOG_VERSION,
                                           PLUGINXX_INTERFACE_LOG_MIN_VERSION,
                                           PLUGINXX_INTERFACE_LOG_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxTasksInterface>("tasks", PLUGINXX_INTERFACE_TASKS_VERSION,
                                             PLUGINXX_INTERFACE_TASKS_MIN_VERSION,
                                             PLUGINXX_INTERFACE_TASKS_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxKindInterface>("kind", PLUGINXX_INTERFACE_KIND_VERSION,
                                            PLUGINXX_INTERFACE_KIND_MIN_VERSION,
                                            PLUGINXX_INTERFACE_KIND_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxNetInterface>("net", PLUGINXX_INTERFACE_NET_VERSION,
                                           PLUGINXX_INTERFACE_NET_MIN_VERSION,
                                           PLUGINXX_INTERFACE_NET_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxUiInterface>("ui", PLUGINXX_INTERFACE_UI_VERSION,
                                          PLUGINXX_INTERFACE_UI_MIN_VERSION,
                                          PLUGINXX_INTERFACE_UI_BASELINE_SIZE);
  checkInterfaceMeta<PluginxxHostVtable>("host_vtable", PLUGINXX_HOST_VTABLE_VERSION,
                                         PLUGINXX_HOST_VTABLE_MIN_VERSION,
                                         PLUGINXX_HOST_VTABLE_BASELINE_SIZE);

  // 成员结束偏移: 偏移 + 成员大小
  const uint32_t logEnd =
      pluginxx::memberEndOffset<&PluginxxLogInterface::log, PluginxxLogInterface>();
  check(logEnd == offsetof(PluginxxLogInterface, log) + sizeof(void *),
        "memberEndOffset = 成员偏移 + 成员大小");
  check(logEnd == sizeof(PluginxxLogInterface), "log 表只有表头与这一个成员");

  // 追加成员判定: 表长不够时不能读那个成员
  check(!pluginxx::interfaceHas<&PluginxxLogInterface::log, PluginxxLogInterface>(nullptr),
        "interfaceHas: 空表判为没有该成员");
  PluginxxLogInterface shortTable = headerOnly<PluginxxLogInterface>();
  check(!pluginxx::interfaceHas<&PluginxxLogInterface::log, PluginxxLogInterface>(&shortTable),
        "interfaceHas: 表长不足判为没有该成员");
  PluginxxLogInterface fullTable{};
  fullTable.version = PLUGINXX_INTERFACE_LOG_VERSION;
  fullTable.struct_size = sizeof(PluginxxLogInterface);
  check(pluginxx::interfaceHas<&PluginxxLogInterface::log, PluginxxLogInterface>(&fullTable),
        "interfaceHas: 完整表判为有该成员");

  // 语义档位判定
  check(!pluginxx::interfaceHasVersion<PluginxxLogInterface>(nullptr, 1),
        "interfaceHasVersion: 空表判为不满足");
  check(pluginxx::interfaceHasVersion<PluginxxLogInterface>(&fullTable, 1),
        "interfaceHasVersion: 达到档位");
  check(!pluginxx::interfaceHasVersion<PluginxxLogInterface>(&fullTable, 99),
        "interfaceHasVersion: 未达到档位");
}

/* ==================== 核心表表头 ==================== */

void *PLUGINXX_CALL fakeVtableAlloc(uint64_t n) {
  return std::malloc(static_cast<size_t>(n));
}

void PLUGINXX_CALL fakeVtableFree(void *p) { std::free(p); }

const void *PLUGINXX_CALL fakeVtableQuery(const PluginxxHost *,
                                          const PluginxxStringView *) {
  return nullptr;
}

void testHostVtableHeader() {
  std::printf("\n-- 核心表表头\n");

  // 偏移固定: 表头在最前。老插件在 offset 0 读到的就是 struct_size, 加载期不会自动发现,
  // 只能靠测试拦住。
  check(offsetof(PluginxxHostVtable, struct_size) == 0,
        "核心表: struct_size 在最前");
  check(offsetof(PluginxxHostVtable, version) == 4, "核心表: version 紧随其后");
  check(offsetof(PluginxxHostVtable, alloc) == 8,
        "核心表: 成员从表头之后开始");
  check(PLUGINXX_HOST_VTABLE_BASELINE_SIZE == sizeof(PluginxxHostVtable),
        "核心表: 基线 = 整表长");
  check(pluginxx::InterfaceMeta<PluginxxHostVtable>::baseline_size ==
            PLUGINXX_HOST_VTABLE_BASELINE_SIZE,
        "核心表: InterfaceMeta 与表头常量一致");

  PluginxxHostVtable shortTable{};
  shortTable.version = PLUGINXX_HOST_VTABLE_VERSION;
  shortTable.struct_size = 8; // 只有表头
  check(!pluginxx_host_vtable_usable(&shortTable),
        "核心表: 表长不足基线判为不可用");
  check(!pluginxx::interfaceHas<&PluginxxHostVtable::query_interface>(&shortTable),
        "核心表: 短表不覆盖成员");

  PluginxxHostVtable oldTable{};
  oldTable.struct_size = sizeof(PluginxxHostVtable);
  oldTable.version = PLUGINXX_HOST_VTABLE_MIN_VERSION - 1;
  check(!pluginxx_host_vtable_usable(&oldTable),
        "核心表: 版本低于最低要求判为不可用");

  PluginxxHostVtable fullTable{};
  fullTable.struct_size = sizeof(PluginxxHostVtable);
  fullTable.version = PLUGINXX_HOST_VTABLE_VERSION;
  fullTable.alloc = &fakeVtableAlloc;
  fullTable.free = &fakeVtableFree;
  fullTable.query_interface = &fakeVtableQuery;
  check(pluginxx_host_vtable_usable(&fullTable), "核心表: 完整表头判为可用");
  check(pluginxx::interfaceHas<&PluginxxHostVtable::query_interface>(&fullTable),
        "核心表: 完整表覆盖成员");
  check(!pluginxx::interfaceHas<&PluginxxHostVtable::query_interface>(
            static_cast<const PluginxxHostVtable *>(nullptr)),
        "核心表: 空表判为没有成员");

  PluginxxStringView iid{};
  iid.data = "x";
  iid.size = 1;

  PluginxxHost host{};
  host.vtable = &shortTable;
  check(pluginxx_host_alloc(&host, 16) == nullptr,
        "表头不可用: alloc 返回空");
  pluginxx_host_free(&host, nullptr);
  check(true, "表头不可用: free 接受空指针");
  check(pluginxx_host_query_interface(&host, &iid) == nullptr,
        "表头不可用: 查表返回空");

  host.vtable = &fullTable;
  void *p = pluginxx_host_alloc(&host, 16);
  check(p != nullptr, "表头可用: alloc 生效");
  pluginxx_host_free(&host, p);
  check(pluginxx_host_query_interface(&host, &iid) == nullptr,
        "表头可用: 查询结果原样返回");

  host.vtable = nullptr;
  check(pluginxx_host_alloc(&host, 16) == nullptr, "没有表时不分配");
}

/* ==================== 能力登记表 ==================== */

/// 声明一条应用能力（`impls: one` + `impl`）
pluginxx::CapabilityDecl appDeclOne(const std::string &id) {
  pluginxx::CapabilityDecl decl;
  decl.id = id;
  decl.impls = pluginxx::CapabilityImpls_e::One;
  decl.merge = pluginxx::CapabilityMerge_e::First;
  decl.phases = pluginxx::kCapabilityPhaseMaskImpl;
  return decl;
}

/// 一条实现行
pluginxx::CapabilityProvider row(const std::string &provider,
                                 pluginxx::CapabilityPhase_e phase,
                                 int32_t priority, int32_t tag) {
  pluginxx::CapabilityProvider r;
  r.provider = provider;
  r.ownerTag = "tag" + std::to_string(tag);
  r.phase = phase;
  r.priority = priority;
  r.start = &fakeStart;
  r.cancel = &fakeCancel;
  r.ctx = reinterpret_cast<void *>(static_cast<intptr_t>(tag));
  return r;
}

void testCapabilityRegistry() {
  std::printf("\n-- 能力登记表（多实现 + 阶段 + 覆盖）\n");
  pluginxx::CapabilityRegistry reg;

  check(!reg.has("demo.echo"), "未登记的能力 has = false");
  check(!reg.declares("demo.echo"), "未声明的能力 declares = false");
  check(reg.get("demo.echo") == nullptr, "未登记的能力 get = nullptr");
  check(reg.providerOf("demo.echo").empty(), "未登记的能力 providerOf 为空串");
  check(reg.names().empty(), "空登记表的 names 为空");

  int ctxA = 1;
  int ctxB = 2;
  check(reg.registerCapability("demo.echo", "plugin_a", &fakeStart, &fakeCancel,
                               &ctxA),
        "登记能力成功（未声明时自动声明单实现）");
  check(reg.has("demo.echo"), "登记后 has = true");
  const auto *entry = reg.get("demo.echo");
  check(entry != nullptr && entry->provider == "plugin_a",
        "登记后 provider 是登记方");
  check(entry != nullptr && entry->start == &fakeStart && entry->cancel == &fakeCancel,
        "登记后回调指针原样保存");
  check(entry != nullptr && entry->ctx == &ctxA, "登记后上下文原样保存");
  check(reg.providerOf("demo.echo") == "plugin_a", "providerOf 返回登记方");

  // 同一插件再次登记 = 同一行的替换（插件会被多个作用域各挂载一次，重复登记不能长出新行）
  check(reg.registerCapability("demo.echo", "plugin_a", &fakeStart, &fakeCancel,
                               &ctxB),
        "同一登记方重复登记成功");
  entry = reg.get("demo.echo");
  check(entry != nullptr && entry->ctx == &ctxB, "重复登记替换成新的上下文");
  check(reg.names().size() == 1, "重复登记不长出新条目");

  // 新语义：impls: one 的 impl 行后登记（含跨插件）整体覆盖
  check(reg.registerCapability("demo.echo", "plugin_b", &fakeStart, &fakeCancel,
                               &ctxB),
        "别的插件登记同名能力成功（覆盖是设计语义）");
  check(reg.providerOf("demo.echo") == "plugin_b", "覆盖后归属跟着新登记方");

  check(!reg.registerCapability("", "plugin_a"), "空能力名被拒");

  // before / after 是干预链：多个插件可以各登记一份
  pluginxx::CapabilityDecl chainDecl;
  chainDecl.id = "demo.chain";
  chainDecl.impls = pluginxx::CapabilityImpls_e::One;
  chainDecl.merge = pluginxx::CapabilityMerge_e::First;
  chainDecl.phases = pluginxx::kCapabilityPhaseMaskImpl |
                     pluginxx::kCapabilityPhaseMaskBefore |
                     pluginxx::kCapabilityPhaseMaskAfter;
  check(reg.declare(chainDecl), "声明带阶段链的能力");
  check(reg.addProvider("demo.chain", row("plugin_a", pluginxx::CapabilityPhase_e::Impl, 0, 1)),
        "登记 impl 行");
  check(reg.addProvider("demo.chain", row("plugin_a", pluginxx::CapabilityPhase_e::Before, 10, 2)),
        "plugin_a 登记 before 行");
  check(reg.addProvider("demo.chain", row("plugin_b", pluginxx::CapabilityPhase_e::Before, 5, 3)),
        "plugin_b 登记 before 行（不覆盖别人）");
  check(reg.addProvider("demo.chain", row("plugin_a", pluginxx::CapabilityPhase_e::After, 0, 4)),
        "plugin_a 登记 after 行");
  {
    const auto beforeRows =
        reg.rowsOf("demo.chain", pluginxx::CapabilityPhase_e::Before);
    check(beforeRows.size() == 2, "before 链共存两行");
    check(beforeRows.size() == 2 && beforeRows[0]->provider == "plugin_b" &&
              beforeRows[1]->provider == "plugin_a",
          "before 链按 priority 升序");
    check(reg.rowsOf("demo.chain", pluginxx::CapabilityPhase_e::Impl).size() == 1,
          "impl 只有一个槽位");
    check(reg.rowsOf("demo.chain", pluginxx::CapabilityPhase_e::After).size() == 1,
          "after 链一行");
  }
  // 同插件同阶段再登记 = 替换那一行（ownerTag 一并参与判定）
  check(reg.addProvider("demo.chain",
                        row("plugin_a", pluginxx::CapabilityPhase_e::Before, 10, 2)),
        "同插件同阶段重复登记成功");
  check(reg.rowsOf("demo.chain", pluginxx::CapabilityPhase_e::Before).size() == 2,
        "同插件同阶段重复登记不长出新行");

  // 阶段未开放：拒绝并写清原因
  {
    pluginxx::CapabilityDecl implOnly = appDeclOne("demo.implOnly");
    check(reg.declare(implOnly), "声明只开放 impl");
    std::string error;
    check(!reg.addProvider(
              "demo.implOnly",
              row("plugin_a", pluginxx::CapabilityPhase_e::After, 0, 9), &error),
          "未开放的阶段被拒");
    check(error.find("after") != std::string::npos, "拒绝原因写明阶段");
  }

  // 未声明就登记：拒绝
  {
    std::string error;
    check(!reg.addProvider("demo.undeclared",
                           row("plugin_a", pluginxx::CapabilityPhase_e::Impl, 0, 1),
                           &error),
          "未声明就登记实现被拒");
    check(error.find("not declared") != std::string::npos, "拒绝原因写明未声明");
  }

  // 声明校验
  {
    pluginxx::CapabilityRegistry r;
    pluginxx::CapabilityDecl empty;
    std::string error;
    check(!r.declare(empty, &error), "空 id 的声明被拒");

    pluginxx::CapabilityDecl noPhases;
    noPhases.id = "demo.none";
    noPhases.phases = 0;
    check(!r.declare(noPhases), "phases 为空的声明被拒");

    pluginxx::CapabilityDecl noImplMany;
    noImplMany.id = "demo.noImplMany";
    noImplMany.impls = pluginxx::CapabilityImpls_e::Many;
    noImplMany.phases = pluginxx::kCapabilityPhaseMaskBefore;
    check(!r.declare(noImplMany), "不开放 impl 却声明多实现被拒");

    pluginxx::CapabilityDecl oneVeto;
    oneVeto.id = "demo.oneVeto";
    oneVeto.impls = pluginxx::CapabilityImpls_e::One;
    oneVeto.merge = pluginxx::CapabilityMerge_e::Veto;
    check(!r.declare(oneVeto), "单实现配 veto 被拒");

    pluginxx::CapabilityDecl negTimeout;
    negTimeout.id = "demo.neg";
    negTimeout.timeoutMs = -1;
    check(!r.declare(negTimeout), "负超时被拒");
  }

  // 应用声明是权威来源：插件不能改
  {
    pluginxx::CapabilityRegistry r;
    pluginxx::CapabilityDecl appDecl = appDeclOne("demo.authority");
    appDecl.phases = pluginxx::kCapabilityPhaseMaskImpl |
                     pluginxx::kCapabilityPhaseMaskBefore;
    check(r.declare(appDecl), "应用声明成功");
    pluginxx::CapabilityDecl pluginDecl = appDeclOne("demo.authority");
    pluginDecl.declaredBy = "plugin_a";
    std::string error;
    check(!r.declare(pluginDecl, &error), "插件覆盖应用声明被拒");
    check(error.find("application") != std::string::npos, "拒绝原因写明应用声明");
  }

  // 插件自声明：卸载时连同声明一起消失；应用声明的保留空槽位
  {
    pluginxx::CapabilityRegistry r;
    pluginxx::CapabilityDecl own;
    own.id = "plugin_a.drive.list";
    own.impls = pluginxx::CapabilityImpls_e::Many;
    own.merge = pluginxx::CapabilityMerge_e::First;
    own.phases = pluginxx::kCapabilityPhaseMaskImpl;
    own.declaredBy = "plugin_a";
    check(r.declare(own), "插件自声明成功");
    check(r.addProvider("plugin_a.drive.list",
                        row("plugin_a", pluginxx::CapabilityPhase_e::Impl, 0, 1)),
          "插件登记自己的实现");
    check(r.removeProvider("plugin_a") == 1, "removeProvider 移除实现行");
    check(!r.declares("plugin_a.drive.list"),
          "插件声明的槽位在最后一行移除后删除");

    pluginxx::CapabilityDecl appDecl = appDeclOne("musicxx.app.only");
    check(r.declare(appDecl), "应用声明成功");
    check(r.removeProvider("plugin_a") == 0, "没有行的插件移除数量为 0");
    check(r.declares("musicxx.app.only"), "应用声明的槽位保留");
  }

  // 精确注销一行 / 旧入口注销整个插件
  {
    pluginxx::CapabilityRegistry r;
    pluginxx::CapabilityDecl decl = appDeclOne("demo.unreg");
    decl.phases = pluginxx::kCapabilityPhaseMaskImpl |
                  pluginxx::kCapabilityPhaseMaskBefore;
    check(r.declare(decl), "声明注销用例");
    check(r.addProvider("demo.unreg", row("plugin_a", pluginxx::CapabilityPhase_e::Impl, 0, 1)),
          "登记 impl");
    check(r.addProvider("demo.unreg", row("plugin_a", pluginxx::CapabilityPhase_e::Before, 0, 1)),
          "登记 before");
    check(r.unregisterProvider("demo.unreg", "plugin_a", "tag1",
                               pluginxx::CapabilityPhase_e::Before),
          "按 ownerTag + 阶段注销一行");
    check(!r.unregisterProvider("demo.unreg", "plugin_a", "tag1",
                                pluginxx::CapabilityPhase_e::Before),
          "重复注销同一行返回 false");
    check(r.has("demo.unreg"), "还有 impl 行时 has = true");
    check(r.unregisterCapability("demo.unreg", "plugin_a"), "旧入口注销整个插件");
    check(!r.has("demo.unreg"), "注销后 has = false");
    check(r.declares("demo.unreg"), "应用声明保留");
    check(!r.unregisterCapability("demo.unreg", "plugin_a"), "重复注销返回 false");
    check(!r.unregisterCapability("demo.unknown", "plugin_a"),
          "注销不存在的条目返回 false");
  }

  // 自省
  {
    pluginxx::CapabilityRegistry r;
    pluginxx::CapabilityDecl decl = appDeclOne("demo.info");
    decl.phases = pluginxx::kCapabilityPhaseMaskImpl |
                  pluginxx::kCapabilityPhaseMaskAfter;
    decl.timeoutMs = 500;
    check(r.declare(decl), "声明自省用例");
    check(r.addProvider("demo.info", row("plugin_a", pluginxx::CapabilityPhase_e::Impl, 0, 1)),
          "登记自省实现");
    const std::string info = r.infoJson("demo.info");
    check(info.find("\"impls\":\"one\"") != std::string::npos, "info 含 impls");
    check(info.find("\"phases\":[\"impl\",\"after\"]") != std::string::npos,
          "info 含 phases");
    check(info.find("\"timeoutMs\":500") != std::string::npos, "info 含 timeoutMs");
    check(info.find("\"provider\":\"plugin_a\"") != std::string::npos,
          "info 含实现行");
    const std::string list = r.listJson();
    check(list.find("demo.info") != std::string::npos, "list 含能力 id");
    check(r.infoJson("demo.unknown").empty(), "未声明能力的 info 为空串");
  }

  // 事件订阅句柄的撤销入口对空指针是空操作 (插件传过期/空句柄不崩)
  pluginxx::unsubscribePluginBroadcast(nullptr);
  check(true, "撤销空的广播订阅句柄不崩");
}

/* ==================== 能力链工具 (补丁合并 / 阶段顺序) ==================== */

void testCapabilityChainHelpers() {
  std::printf("\n-- 能力链工具\n");
  using pluginxx::detail::mergeJsonPatch;
  using pluginxx::detail::parseJson;

  auto base  = parseJson(R"({"a":1,"b":{"c":2,"d":3},"e":[1,2]})");
  auto patch = parseJson(R"({"b":{"c":20},"e":[9],"f":true})");
  check(base.ok && patch.ok, "解析对象与补丁");
  auto target = base.value;
  mergeJsonPatch(target, patch.value);
  check(target["a"].is_number() && target["a"].get<int>() == 1,
        "补丁不动没提到的键");
  check(target["b"]["c"].get<int>() == 20, "嵌套对象逐键合并");
  check(target["b"]["d"].get<int>() == 3, "嵌套对象保留没提到的子键");
  check(target["e"].is_array() && target["e"].size() == 1, "数组整体替换");
  check(target["f"].is_bool(), "新键加入");

  auto scalar = parseJson("42");
  auto object = parseJson(R"({"a":1})");
  mergeJsonPatch(object.value, scalar.value);
  check(object.value.is_number(), "非对象补丁直接替换目标");

  check(!parseJson("").ok, "空串解析失败");
  check(!parseJson("{bad").ok, "坏 JSON 解析失败");

  pluginxx::CapabilityRegistry reg;
  pluginxx::CapabilityDecl   decl;
  decl.id     = "demo.chain";
  decl.impls  = pluginxx::CapabilityImpls_e::Many;
  decl.merge  = pluginxx::CapabilityMerge_e::First;
  decl.phases = pluginxx::kCapabilityPhaseMaskBefore | pluginxx::kCapabilityPhaseMaskImpl |
                pluginxx::kCapabilityPhaseMaskAfter;
  check(reg.declare(decl), "声明三阶段能力");
  check(reg.addProvider("demo.chain",
                        row("plugin_a", pluginxx::CapabilityPhase_e::Before, 10, 1)),
        "登记 before (priority 10)");
  check(reg.addProvider("demo.chain",
                        row("plugin_b", pluginxx::CapabilityPhase_e::Before, 5, 2)),
        "登记 before (priority 5)");
  check(reg.addProvider("demo.chain",
                        row("plugin_a", pluginxx::CapabilityPhase_e::Impl, 0, 3)),
        "登记 impl");
  check(reg.addProvider("demo.chain",
                        row("plugin_a", pluginxx::CapabilityPhase_e::After, 10, 4)),
        "登记 after (priority 10)");
  check(reg.addProvider("demo.chain",
                        row("plugin_b", pluginxx::CapabilityPhase_e::After, 5, 5)),
        "登记 after (priority 5)");

  std::vector<pluginxx::CapabilityProvider> out;
  pluginxx::detail::appendStage(out, reg, "demo.chain",
                                pluginxx::CapabilityPhase_e::Before, false);
  check(out.size() == 2 && out[0].priority == 5 && out[1].priority == 10,
        "before 阶段按 priority 升序");
  out.clear();
  pluginxx::detail::appendStage(out, reg, "demo.chain",
                                pluginxx::CapabilityPhase_e::After, true);
  check(out.size() == 2 && out[0].priority == 10 && out[1].priority == 5,
        "after 阶段倒序");
  out.clear();
  pluginxx::detail::appendStage(out, reg, "demo.chain",
                                pluginxx::CapabilityPhase_e::Impl, false);
  check(out.size() == 1, "impl 阶段只有一行");
}

/* ==================== 广播注册表 ==================== */

void testBroadcastRegistry() {
  std::printf("\n-- 广播注册表（缓存 / 发布权限 / 订阅即推）\n");
  pluginxx::BroadcastRegistry reg;

  check(!reg.declares("musicxx.state.player"), "未声明的频道 declares = false");
  check(reg.ids().empty(), "空登记表没有频道");
  {
    std::string error;
    check(!reg.publish("musicxx.state.player", "{}", "",
                       &error),
          "未声明的频道发布被拒");
    check(error.find("not declared") != std::string::npos, "拒绝原因写明未声明");
    std::string value;
    check(!reg.read("musicxx.state.player", &value), "未声明的频道读不到值");
    check(reg.subscribe("musicxx.state.player", "plugin_a",
                        [](std::string_view) {}, {}, &error) == 0,
          "未声明的频道订阅失败");
  }

  pluginxx::BroadcastDecl state;
  state.id = "musicxx.state.player";
  state.cache = pluginxx::BroadcastCache_e::Latest;
  state.publish = pluginxx::BroadcastPublisher_e::Owner;
  state.pushOnSubscribe = true;
  state.coalesce = true;
  check(reg.declare(state), "声明带当前值的频道（应用属主）");

  std::vector<std::string> seen;
  const uint64_t token = reg.subscribe("musicxx.state.player", "plugin_a",
                                      [&seen](std::string_view v) {
                                        seen.emplace_back(v);
                                      });
  check(token != 0, "订阅成功返回令牌");
  check(seen.empty(), "还没有值时订阅即推不回调");

  check(reg.publish("musicxx.state.player", R"({"playing":true})", ""),
        "应用发布带当前值的频道成功");
  check(seen.size() == 1 && seen[0] == R"({"playing":true})",
        "订阅方收到发布值");
  check(reg.publish("musicxx.state.player", R"({"playing":false})", ""),
        "应用再次发布带当前值的频道成功");
  {
    std::string value;
    check(reg.read("musicxx.state.player", &value) &&
              value == R"({"playing":false})",
          "读当前值只有最后一份");
    check(seen.size() == 2 && seen.back() == R"({"playing":false})",
          "订阅方收到最后一次");
  }
  {
    std::string error;
    check(!reg.publish("musicxx.state.player", "{}", "plugin_a", &error),
          "插件发布属主频道被拒");
    check(error.find("owned by") != std::string::npos, "拒绝原因写明属主");
  }
  // 订阅即推：新订阅立刻拿到当前值
  {
    std::vector<std::string> pushed;
    const uint64_t t2 = reg.subscribe("musicxx.state.player", "plugin_b",
                                     [&pushed](std::string_view v) {
                                       pushed.emplace_back(v);
                                     });
    check(t2 != 0 && pushed.size() == 1 &&
              pushed[0] == R"({"playing":false})",
          "订阅即推拿到当前值");
    check(reg.unsubscribe("musicxx.state.player", t2), "订阅即推后退订成功");
  }

  // 共享频道：任何人都能发布、订阅即推、不合并
  pluginxx::BroadcastDecl var;
  var.id = "plugin_a.volume";
  var.cache = pluginxx::BroadcastCache_e::Latest;
  var.publish = pluginxx::BroadcastPublisher_e::Anyone;
  var.pushOnSubscribe = true;
  var.coalesce = false;
  check(reg.declare(var), "声明共享频道（任何人可发布）");
  {
    std::vector<std::string> values;
    const uint64_t t = reg.subscribe("plugin_a.volume", "plugin_a",
                                    [&values](std::string_view v) {
                                      values.emplace_back(v);
                                    });
    check(t != 0, "共享频道订阅成功");
    check(reg.publish("plugin_a.volume", "10", "plugin_a"),
          "插件发布共享频道成功");
    check(reg.publish("plugin_a.volume", "20", "plugin_b"),
          "另一个插件发布同一个共享频道成功");
    check(reg.publish("plugin_a.volume", "30", ""),
          "应用发布共享频道成功");
    check(values.size() == 3 && values.back() == "30",
          "coalesce: false 时每次发布都投递");
    std::string value;
    check(reg.read("plugin_a.volume", &value) && value == "30",
          "共享频道读当前值");
  }

  // 事件频道：没有当前值，订阅收到每一条
  pluginxx::BroadcastDecl event;
  event.id = "plugin_a.net";
  event.cache = pluginxx::BroadcastCache_e::None;
  event.publish = pluginxx::BroadcastPublisher_e::Anyone;
  event.owner = "plugin_a";
  check(reg.declare(event), "声明事件频道（插件属主）");
  {
    std::vector<std::string> events;
    const uint64_t t = reg.subscribe("plugin_a.net", "plugin_b",
                                     [&events](std::string_view v) {
                                       events.emplace_back(v);
                                     });
    check(t != 0, "事件频道订阅成功");
    check(reg.publish("plugin_a.net", R"({"n":1})", "plugin_a"), "发布事件 1");
    check(reg.publish("plugin_a.net", R"({"n":2})", "plugin_a"), "发布事件 2");
    check(events.size() == 2, "cache: none 时两条都收到");
    std::string value;
    check(!reg.read("plugin_a.net", &value), "cache: none 读不到当前值");
    // 订阅的回调捕获了块内变量, 离开块之前必须退订 (真实调用方由实例卸载路径撤销)
    check(reg.unsubscribe("plugin_a.net", t), "事件频道退订成功");
  }

  // 系统频道：插件不能写
  pluginxx::BroadcastDecl system;
  system.id = "musicxx.system.debug";
  system.scope = pluginxx::BroadcastScope_e::System;
  system.cache = pluginxx::BroadcastCache_e::Latest;
  check(reg.declare(system), "声明系统频道");
  {
    std::string error;
    check(!reg.publish("musicxx.system.debug", "{}", "plugin_a", &error),
          "插件发布系统频道被拒");
    check(error.find("system") != std::string::npos, "拒绝原因写明系统频道");
    check(reg.publish("musicxx.system.debug", "{}", ""), "应用发布系统频道成功");
  }
  {
    pluginxx::BroadcastDecl bad = system;
    bad.id = "musicxx.system.bad";
    bad.publish = pluginxx::BroadcastPublisher_e::Anyone;
    check(!reg.declare(bad), "系统频道声明 anyone 可发布被拒");
    pluginxx::BroadcastDecl badPush = event;
    badPush.id = "plugin_a.badPush";
    badPush.pushOnSubscribe = true;
    check(!reg.declare(badPush), "cache: none 配订阅即推被拒");
    pluginxx::BroadcastDecl empty;
    check(!reg.declare(empty), "空 id 的广播声明被拒");
  }

  // 应用声明不能被插件覆盖
  {
    pluginxx::BroadcastDecl pluginDecl = state;
    pluginDecl.owner = "plugin_a";
    std::string error;
    check(!reg.declare(pluginDecl, &error), "插件覆盖应用声明被拒");
    check(error.find("application") != std::string::npos, "拒绝原因写明应用声明");
  }

  // 订阅回调抛异常不影响其它订阅者与发布结果
  {
    pluginxx::BroadcastDecl throwing = event;
    throwing.id = "plugin_a.throwing";
    check(reg.declare(throwing), "声明异常回调用例频道");
    int goodCalls = 0;
    check(reg.subscribe("plugin_a.throwing", "plugin_b",
                        [](std::string_view) {
                          throw std::runtime_error("boom");
                        }) != 0,
          "登记抛异常的订阅");
    check(reg.subscribe("plugin_a.throwing", "plugin_c",
                        [&goodCalls](std::string_view) { ++goodCalls; }) != 0,
          "登记正常订阅");
    check(reg.publish("plugin_a.throwing", "{}", "plugin_a"),
          "有订阅抛异常时发布仍成功");
    check(goodCalls == 1, "抛异常的订阅不影响后面的订阅");
  }

  // 退订
  {
    int calls = 0;
    const uint64_t t = reg.subscribe("plugin_a.net", "plugin_b",
                                    [&calls](std::string_view) { ++calls; });
    check(t != 0, "登记待退订的订阅");
    check(reg.unsubscribe("plugin_a.net", t), "退订成功");
    check(!reg.unsubscribe("plugin_a.net", t), "重复退订返回 false");
    check(reg.publish("plugin_a.net", "{}", "plugin_a"), "退订后发布成功");
    check(calls == 0, "退订后不再收到");

    check(reg.subscribe("plugin_a.volume", "plugin_d",
                        [](std::string_view) {}) != 0,
          "登记按属主退订的订阅");
    check(reg.removeSubscriber("plugin_d") >= 1, "按属主批量退订");
    check(reg.removeSubscriber("plugin_d") == 0, "重复按属主退订数量为 0");
    check(reg.removeChannelsOwnedBy("plugin_a") == 2,
          "按属主删除插件频道（net / throwing）");
    check(!reg.declares("plugin_a.net"), "插件频道删除后查不到");
    check(reg.declares("musicxx.state.player"), "应用频道不受影响");
  }

  // 自省
  {
    const std::string info = reg.infoJson("musicxx.state.player");
    check(info.find("\"cache\":\"latest\"") != std::string::npos, "info 含 cache");
    check(info.find("\"publish\":\"owner\"") != std::string::npos,
          "info 含 publish");
    check(info.find("\"pushOnSubscribe\":true") != std::string::npos,
          "info 含 pushOnSubscribe");
    check(info.find("\"hasValue\":true") != std::string::npos, "info 含 hasValue");
    const std::string list = reg.listJson();
    check(list.find("musicxx.state.player") != std::string::npos,
          "list 含频道 id");
    check(reg.infoJson("musicxx.unknown.channel").empty(),
          "未声明频道的 info 为空串");
  }
}

} // namespace

/* ==================== 广播订阅限频 ==================== */

namespace {

/// 假调度器: 只记下"到点要做什么", 由用例决定何时执行
///
/// 注册表用单调时钟判断"间隔到没到", 所以时序用例真的等一小会儿 (kIntervalMs);
/// 调度器只负责把补发任务交回用例执行。
void testBroadcastRateLimit() {
  std::printf("\n-- 广播订阅限频（intervalMs / delay / drop）\n");
  pluginxx::BroadcastRegistry reg;
  std::vector<std::function<void()>> armed;
  reg.setScheduler([&armed](int64_t delayMs, std::function<void()> task) {
    check(delayMs >= 0, "补发延迟不为负");
    armed.push_back(std::move(task));
  });
  auto runArmed = [&armed]() {
    std::vector<std::function<void()>> tasks;
    tasks.swap(armed);
    for (auto &task : tasks) {
      task();
    }
  };
  auto sleepMs = [](int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
  };
  // 限频窗口留宽一些: Debug + ASan 下打印与系统调度抖动可能占到几十毫秒,
  // 窗口太窄会把"窗口内发布"算成已经到点。等补发时多等一点, 保证已经过了窗口。
  constexpr int64_t kIntervalMs   = 200;
  constexpr int     kPastWindowMs = 260;

  pluginxx::BroadcastDecl tick;
  tick.id = "musicxx.test.tick";
  tick.cache = pluginxx::BroadcastCache_e::Latest;
  check(reg.declare(tick), "声明限频用例频道");

  // 1) intervalMs = 0：每次发布都通知（等价改动前的行为）
  {
    std::vector<std::string> seen;
    const uint64_t t = reg.subscribe(
        "musicxx.test.tick", "plugin_zero",
        [&seen](std::string_view v) { seen.emplace_back(v); },
        pluginxx::BroadcastSubscribeOptions{0, pluginxx::BroadcastLimitMode_e::Delay});
    check(t != 0, "不限频订阅成功");
    check(reg.publish("musicxx.test.tick", "1", ""), "不限频发布 1");
    check(reg.publish("musicxx.test.tick", "2", ""), "不限频发布 2");
    check(seen.size() == 2 && seen[0] == "1" && seen[1] == "2",
          "intervalMs = 0 时每次广播都通知");
    check(reg.unsubscribe("musicxx.test.tick", t), "不限频订阅退订成功");
  }

  // 2) delay：第一条立即到达，窗口内只留最新一条，到点补发
  {
    std::vector<std::string> seen;
    const uint64_t t = reg.subscribe(
        "musicxx.test.tick", "plugin_delay",
        [&seen](std::string_view v) { seen.emplace_back(v); },
        pluginxx::BroadcastSubscribeOptions{kIntervalMs, pluginxx::BroadcastLimitMode_e::Delay});
    check(t != 0, "delay 订阅成功");
    check(reg.publish("musicxx.test.tick", "a", ""), "delay 发布 a");
    check(seen.size() == 1 && seen[0] == "a", "订阅后的第一条通知立即到达");
    check(reg.publish("musicxx.test.tick", "b", ""), "delay 窗口内发布 b");
    check(reg.publish("musicxx.test.tick", "c", ""), "delay 窗口内发布 c");
    check(seen.size() == 1, "delay 窗口内不立即通知");
    sleepMs(kPastWindowMs);
    runArmed();
    check(seen.size() == 2 && seen[1] == "c", "delay 到点补发只发最新一条");
    check(reg.unsubscribe("musicxx.test.tick", t), "delay 订阅退订成功");
  }

  // 3) drop：窗口内的通知直接丢掉
  {
    std::vector<std::string> seen;
    const uint64_t t = reg.subscribe(
        "musicxx.test.tick", "plugin_drop",
        [&seen](std::string_view v) { seen.emplace_back(v); },
        pluginxx::BroadcastSubscribeOptions{kIntervalMs, pluginxx::BroadcastLimitMode_e::Drop});
    check(t != 0, "drop 订阅成功");
    check(reg.publish("musicxx.test.tick", "x", ""), "drop 发布 x");
    check(reg.publish("musicxx.test.tick", "y", ""), "drop 窗口内发布 y");
    check(seen.size() == 1 && seen[0] == "x", "drop 窗口内的通知被丢掉");
    check(armed.empty(), "drop 模式不排补发");
    sleepMs(kPastWindowMs);
    check(reg.publish("musicxx.test.tick", "z", ""), "drop 已过间隔再发布 z");
    check(seen.size() == 2 && seen[1] == "z", "drop 过了间隔的通知照常到达");
    check(reg.unsubscribe("musicxx.test.tick", t), "drop 订阅退订成功");
  }

  // 4) 负数间隔按 0 处理
  {
    std::vector<std::string> seen;
    const uint64_t t = reg.subscribe(
        "musicxx.test.tick", "plugin_neg",
        [&seen](std::string_view v) { seen.emplace_back(v); },
        pluginxx::BroadcastSubscribeOptions{-5, pluginxx::BroadcastLimitMode_e::Delay});
    check(t != 0, "负数间隔订阅成功");
    check(reg.publish("musicxx.test.tick", "n1", ""), "负数间隔发布 n1");
    check(reg.publish("musicxx.test.tick", "n2", ""), "负数间隔发布 n2");
    check(seen.size() == 2, "intervalMs 为负时按不限频处理");
    check(reg.unsubscribe("musicxx.test.tick", t), "负数间隔订阅退订成功");
  }

  // 5) pushOnSubscribe 补的当前值算第一条通知（也是限频窗口的起点）
  {
    pluginxx::BroadcastDecl snapshot = tick;
    snapshot.id = "musicxx.test.push";
    snapshot.pushOnSubscribe = true;
    check(reg.declare(snapshot), "声明订阅即推频道");
    check(reg.publish("musicxx.test.push", "current", ""), "给订阅即推频道写初值");
    std::vector<std::string> seen;
    const uint64_t t = reg.subscribe(
        "musicxx.test.push", "plugin_push",
        [&seen](std::string_view v) { seen.emplace_back(v); },
        pluginxx::BroadcastSubscribeOptions{kIntervalMs, pluginxx::BroadcastLimitMode_e::Delay});
    check(seen.size() == 1 && seen[0] == "current", "订阅即推先拿到当前值");
    check(reg.publish("musicxx.test.push", "next", ""), "订阅即推后立刻发布");
    check(seen.size() == 1, "订阅即推算第一条：紧接着的广播进窗口");
    sleepMs(kPastWindowMs);
    runArmed();
    check(seen.size() == 2 && seen[1] == "next", "窗口结束后补发最新值");
    check(reg.unsubscribe("musicxx.test.push", t), "订阅即推订阅退订成功");
  }

  // 6) 退订取消补发
  {
    std::vector<std::string> seen;
    const uint64_t t = reg.subscribe(
        "musicxx.test.tick", "plugin_cancel",
        [&seen](std::string_view v) { seen.emplace_back(v); },
        pluginxx::BroadcastSubscribeOptions{kIntervalMs, pluginxx::BroadcastLimitMode_e::Delay});
    check(t != 0, "待取消的订阅成功");
    check(reg.publish("musicxx.test.tick", "first", ""), "发布 first");
    check(reg.publish("musicxx.test.tick", "pending", ""), "发布 pending");
    check(reg.unsubscribe("musicxx.test.tick", t), "带待补发的订阅退订成功");
    sleepMs(kPastWindowMs);
    runArmed();
    check(seen.size() == 1, "退订后不再补发");
    // 订阅方走的渠道与 pushOnSubscribe 不同: 这里再确认一次"按所有者退订"也会丢掉待补发
    std::vector<std::string> other;
    check(reg.subscribe(
              "musicxx.test.tick", "plugin_cancel2",
              [&other](std::string_view v) { other.emplace_back(v); },
              pluginxx::BroadcastSubscribeOptions{kIntervalMs,
                                                  pluginxx::BroadcastLimitMode_e::Delay}) !=
              0,
          "第二个待取消的订阅成功");
    check(reg.publish("musicxx.test.tick", "o1", ""), "为第二个订阅发布 o1");
    check(reg.publish("musicxx.test.tick", "o2", ""), "为第二个订阅发布 o2");
    check(reg.removeSubscriber("plugin_cancel2") == 1, "按属主退订成功");
    sleepMs(kPastWindowMs);
    runArmed();
    check(other.size() == 1, "按属主退订后不再补发");
  }

  // 7) 自省里看得到每个订阅的频率
  {
    std::vector<std::string> seen;
    const uint64_t t = reg.subscribe(
        "musicxx.test.tick", "plugin_info",
        [&seen](std::string_view v) { seen.emplace_back(v); },
        pluginxx::BroadcastSubscribeOptions{200, pluginxx::BroadcastLimitMode_e::Drop});
    const std::string info = reg.infoJson("musicxx.test.tick");
    check(info.find("\"intervalMs\":200") != std::string::npos,
          "自省含订阅间隔");
    check(info.find("\"mode\":\"drop\"") != std::string::npos,
          "自省含订阅间隔的处理方式");
    check(info.find("\"publish\":\"owner\"") != std::string::npos,
          "自省含发布权限");
    reg.unsubscribe("musicxx.test.tick", t);
  }
}

} // namespace

/* ==================== 能力与广播声明表（生成物） ==================== */

namespace {

/// 声明的 id 必须落在两个命名空间之一
bool cppIdNamespaced(const char *id) {
  if (!id) {
    return false;
  }
  return std::strncmp(id, "musicxx.", 8) == 0 ||
         std::strncmp(id, "plugin.", 7) == 0;
}

/// 一条能力声明的编码自洽（与 tools/capabilities.def.json 的校验规则一致）
bool cppCapabilityConsistent(const MusicxxCapabilityDecl &decl) {
  const bool openForImpl =
      (decl.phase_mask & MUSICXX_CAPABILITY_PHASE_MASK_IMPLEMENTATION) != 0;
  // 通道位掩码只用声明的三位
  if ((decl.channels & (MUSICXX_CAPABILITY_CHANNEL_CLI |
                        MUSICXX_CAPABILITY_CHANNEL_MCP |
                        MUSICXX_CAPABILITY_CHANNEL_PLUGIN)) != decl.channels) {
    return false;
  }
  // 不开放实现时只有一个槽位、没有合并策略
  if (!openForImpl &&
      (decl.impls != MUSICXX_CAPABILITY_IMPLEMENTATIONS_ONE || decl.merge != 0)) {
    return false;
  }
  // 多实现共存时必须写合并策略
  if (openForImpl && decl.impls == MUSICXX_CAPABILITY_IMPLEMENTATIONS_MANY &&
      decl.merge != MUSICXX_CAPABILITY_MERGE_FIRST &&
      decl.merge != MUSICXX_CAPABILITY_MERGE_VETO) {
    return false;
  }
  return true;
}

void testCapabilityDeclarations() {
  std::printf("\n-- 能力与广播声明表\n");
  check(musicxxCapabilityDeclCount > 0, "能力声明表非空");
  check(musicxxBroadcastDeclCount > 0, "广播声明表非空");

  bool idsOk = true;
  bool idsUnique = true;
  bool consistent = true;
  for (size_t i = 0; i < musicxxCapabilityDeclCount; ++i) {
    const MusicxxCapabilityDecl &decl = musicxxCapabilityDecls[i];
    if (!cppIdNamespaced(decl.id)) {
      idsOk = false;
    }
    if (!cppCapabilityConsistent(decl)) {
      consistent = false;
    }
    for (size_t j = i + 1; j < musicxxCapabilityDeclCount; ++j) {
      if (std::strcmp(decl.id, musicxxCapabilityDecls[j].id) == 0) {
        idsUnique = false;
      }
    }
  }
  check(idsOk, "每条能力 id 都在 musicxx.* / plugin.* 命名空间里");
  check(idsUnique, "能力 id 不重复");
  check(consistent, "每条能力声明的 impls / merge / phases 自洽");

  bool broadcastIdsOk = true;
  bool broadcastIdsUnique = true;
  bool broadcastConsistent = true;
  for (size_t i = 0; i < musicxxBroadcastDeclCount; ++i) {
    const MusicxxBroadcastDecl &decl = musicxxBroadcastDecls[i];
    if (!cppIdNamespaced(decl.id)) {
      broadcastIdsOk = false;
    }
    // 没有当前值就不能"订阅即推值"
    if (decl.push_on_subscribe != 0 &&
        decl.cache != MUSICXX_BROADCAST_CACHE_LATEST) {
      broadcastConsistent = false;
    }
    if (decl.cache != MUSICXX_BROADCAST_CACHE_NONE &&
        decl.cache != MUSICXX_BROADCAST_CACHE_LATEST) {
      broadcastConsistent = false;
    }
    for (size_t j = i + 1; j < musicxxBroadcastDeclCount; ++j) {
      if (std::strcmp(decl.id, musicxxBroadcastDecls[j].id) == 0) {
        broadcastIdsUnique = false;
      }
    }
  }
  check(broadcastIdsOk, "每条广播 id 都在 musicxx.* / plugin.* 命名空间里");
  check(broadcastIdsUnique, "广播 id 不重复");
  check(broadcastConsistent, "每条广播声明的 cache / pushOnSubscribe 自洽");

  // 返回码：码表只有一份（pluginxx/api/result.h），名称全局唯一、每码落在自己那一段、
  // 自定义两段查不到名称但类别对。JSON 与上层接口按名称判断，所以这张表也是对外契约。
  {
    struct CodeRow {
      int32_t code;
      const char *name;
      const char *category;
    };
    const CodeRow rows[] = {
        {PLUGINXX_RESULT_OK, "ok", "ok"},
        {PLUGINXX_RESULT_ERROR_ARG, "invalid_argument", "general"},
        {PLUGINXX_RESULT_ERROR_STATE, "invalid_state", "general"},
        {PLUGINXX_RESULT_ERROR_JSON, "invalid_json", "general"},
        {PLUGINXX_RESULT_ERROR_NOT_FOUND, "not_found", "general"},
        {PLUGINXX_RESULT_ERROR_TIMEOUT, "timeout", "general"},
        {PLUGINXX_RESULT_ERROR_PERMISSION, "permission_denied", "general"},
        {PLUGINXX_RESULT_ERROR_BUSY, "busy", "general"},
        {PLUGINXX_RESULT_ERROR_NO_MEMORY, "out_of_memory", "general"},
        {PLUGINXX_RESULT_ERROR_NOT_DECLARED, "not_declared", "broadcast"},
        {PLUGINXX_RESULT_ERROR_NO_VALUE, "no_value", "broadcast"},
        {PLUGINXX_RESULT_ERROR_ENDED, "ended", "broadcast"},
        {PLUGINXX_RESULT_ERROR_NOT_OWNER, "not_owner", "broadcast"},
        {PLUGINXX_RESULT_ERROR_NOT_READY, "not_ready", "lifecycle"},
        {PLUGINXX_RESULT_ERROR_INTERNAL, "internal", "internal"},
    };
    bool namesOk  = true;
    bool catsOk   = true;
    std::vector<std::string> names;
    for (const CodeRow &row : rows) {
      const char *name = pluginxx::result::nameOf(row.code);
      if (!name || std::string{name} != row.name) {
        namesOk = false;
      }
      if (std::string{pluginxx::result::categoryOf(row.code)} != row.category) {
        catsOk = false;
      }
      if (name) {
        names.push_back(name);
      }
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    check(namesOk, "每个返回码都能查回约定的名称");
    check(names.size() == sizeof(rows) / sizeof(rows[0]),
          "返回码名称全局唯一");
    check(catsOk, "每个返回码落在自己那一段");
    check(pluginxx::result::nameOf(-5000) == nullptr &&
              std::string{pluginxx::result::categoryOf(-5000)} == "app_custom",
          "应用自定义段没有名称，但类别对");
    check(pluginxx::result::nameOf(-10000) == nullptr &&
              std::string{pluginxx::result::categoryOf(-10000)} ==
                  "plugin_custom",
          "插件自定义段没有名称，但类别对");
    check(pluginxx::result::nameOf(-20000) == nullptr &&
              std::string{pluginxx::result::categoryOf(-20000)} == "unknown",
          "低于自定义区间未定义（类别 unknown）");
  }

  // 具体声明：换表（阶段 P1）之后这些字段是插件框架判阶段的依据，先钉住几个代表
  const MusicxxCapabilityDecl *seek =
      musicxxCapabilityDeclOf("musicxx.player.seek");
  check(seek != nullptr, "查得到 musicxx.player.seek");
  check(seek && seek->impls == MUSICXX_CAPABILITY_IMPLEMENTATIONS_ONE &&
            seek->merge == 0 && // 0 = 不适用（固定实现没有实现链可合）
            seek->timeout_ms == 500,
        "seek：实现固定（one、无合并策略）+ 500 ms");
  check(seek && (seek->phase_mask & MUSICXX_CAPABILITY_PHASE_MASK_IMPLEMENTATION) == 0 &&
            (seek->phase_mask & MUSICXX_CAPABILITY_PHASE_MASK_BEFORE) != 0 &&
            (seek->phase_mask & MUSICXX_CAPABILITY_PHASE_MASK_AFTER) != 0,
        "seek：只开放 before 与 after（impl 注册被拒）");
  check(seek && (seek->channels & MUSICXX_CAPABILITY_CHANNEL_CLI) != 0,
        "seek：也能当命令调");

  const MusicxxCapabilityDecl *lyricCache =
      musicxxCapabilityDeclOf("musicxx.lyric.load.cache");
  check(lyricCache && lyricCache->timeout_ms == 8000 &&
            (lyricCache->phase_mask & MUSICXX_CAPABILITY_PHASE_MASK_BEFORE) != 0,
        "歌词缓存阶段：8 s、开放 before");

  const MusicxxCapabilityDecl *featureCall =
      musicxxCapabilityDeclOf("musicxx.feature.point.call");
  check(featureCall != nullptr &&
            (featureCall->channels & MUSICXX_CAPABILITY_CHANNEL_CLI) != 0,
        "通用功能埋点通道：对外暴露命令行");

  check(musicxxCapabilityDeclOf("musicxx.unknown.point") == nullptr,
        "未知能力返回 NULL");
  check(musicxxCapabilityDeclOf(nullptr) == nullptr, "空 id 返回 NULL");

  const MusicxxBroadcastDecl *statePlayer =
      musicxxBroadcastDeclOf("musicxx.state.player");
  check(statePlayer && statePlayer->cache == MUSICXX_BROADCAST_CACHE_LATEST &&
            statePlayer->push_on_subscribe == 1,
        "带当前值的频道：订阅即推");
  const MusicxxBroadcastDecl *songChanged =
      musicxxBroadcastDeclOf("musicxx.song.changed");
  check(songChanged && songChanged->cache == MUSICXX_BROADCAST_CACHE_NONE &&
            songChanged->push_on_subscribe == 0,
        "业务事件：没有当前值");
  check(musicxxBroadcastDeclOf("musicxx.unknown.channel") == nullptr,
        "未知广播返回 NULL");

  // 两张表各自寻址：同一个字符串会各查各的表（删掉 `musicxx.app.foreground` / `.background`
  // 两条广播之后，预设表里没有同名条目，这里改成验证“只声明为广播的 id 不在能力表里”）
  check(musicxxBroadcastDeclOf("musicxx.app.started") != nullptr &&
            musicxxCapabilityDeclOf("musicxx.app.started") == nullptr,
        "只声明为广播的 id 不在能力表里");
}

/// 插件形态注册表：预置形态不能被随便接管，接管不改代次，撤销回到自带实现
void testKindRegistry() {
  pluginxx::PluginxxKindSpec nativeSpec;
  nativeSpec.kind                = "native";
  nativeSpec.builtin             = true;
  nativeSpec.requiresPluginAbi   = true;
  nativeSpec.interfaceVersion    = 7;
  nativeSpec.minInterfaceVersion = 7;

  pluginxx::PluginxxKindSpec jsSpec;
  jsSpec.kind              = "js";
  jsSpec.builtin           = true;
  jsSpec.requiresPluginAbi = false;
  jsSpec.interfaceVersion  = 3;
  jsSpec.minInterfaceVersion = 3;

  pluginxx::PluginxxKindRegistry kinds({nativeSpec, jsSpec}, /*defaultInterfaceVersion=*/7);

  // 未登记的形态: 按动态库处理 (框架不知道它是怎么编的), 也查不到声明
  check(kinds.find("no_such_kind") == nullptr, "未登记的形态查不到声明");
  check(kinds.requiresPluginAbi("no_such_kind"), "未登记的形态按动态库处理");

  // 动态库形态不允许插件接管
  {
    pluginxx::PluginxxKindSpec take;
    take.kind           = "native";
    take.provider       = "alt_runner";
    take.loadCapability = "plugin.alt_runner.load";
    std::string err;
    check(!kinds.registerKind(take, /*overrideBuiltin=*/true, err),
          "native 形态不能被插件接管");
    check(err.find("native-library") != std::string::npos,
          "拒绝理由是动态库形态不能接管");
  }

  // 不写 overrideBuiltin 时不能接管
  {
    pluginxx::PluginxxKindSpec take;
    take.kind           = "js";
    take.provider       = "alt_runner";
    take.loadCapability = "plugin.alt_runner.load";
    std::string err;
    check(!kinds.registerKind(take, /*overrideBuiltin=*/false, err),
          "不带 overrideBuiltin 时不能接管预置形态");
    check(err.find("overrideBuiltin") != std::string::npos,
          "拒绝理由提示要写 overrideBuiltin");
  }

  // 接管后由该插件提供, 接口代次对沿用自带声明 (不让接管者改)
  {
    pluginxx::PluginxxKindSpec take;
    take.kind                = "js";
    take.provider            = "alt_runner";
    take.loadCapability      = "plugin.alt_runner.load";
    take.unloadCapability    = "plugin.alt_runner.unload";
    take.interfaceVersion    = 99;
    take.minInterfaceVersion = 99;
    std::string err;
    check(kinds.registerKind(take, /*overrideBuiltin=*/true, err), "js 形态可以被接管");
    const pluginxx::PluginxxKindSpec *taken = kinds.find("js");
    check(taken != nullptr && taken->provider == "alt_runner",
          "接管后由接管者提供");
    check(taken != nullptr && taken->builtin, "接管项仍标成预置形态");
    check(taken != nullptr && taken->interfaceVersion == 3 &&
              taken->minInterfaceVersion == 3,
          "接管不改接口代次 (沿用自带声明)");
    check(taken != nullptr && !taken->frameworkOwned(),
          "接管后不再算框架自己实现");

    // 别的插件不能再抢已被接管的形态
    pluginxx::PluginxxKindSpec other;
    other.kind           = "js";
    other.provider       = "other_runner";
    other.loadCapability = "plugin.other_runner.load";
    std::string otherErr;
    check(!kinds.registerKind(other, /*overrideBuiltin=*/true, otherErr),
          "同一形态只能由一个插件接管");
  }

  // 撤销后回到自带实现
  {
    std::string err;
    check(kinds.unregisterKind("js", "alt_runner", err), "接管者可以撤销自己的注册");
    const pluginxx::PluginxxKindSpec *back = kinds.find("js");
    check(back != nullptr && back->frameworkOwned(), "撤销后回到自带实现");
    check(back != nullptr && back->interfaceVersion == 3, "撤销后代次回到自带声明");
  }
}

/// 界面内容注册表：生成失败只推进版本号，上一份正文保留
void testUiContentKeepsLastOnFailure() {
  pluginxx::host::UiRegistry registry;
  registry.nextContentSeq();
  pluginxx::host::UiContent content;
  content.plugin   = "demo";
  content.pluginId = "demo";
  content.id       = "card";
  content.fullId   = "plugin.demo.card";
  content.slot     = "musicxx.ui.playing.visualizer";
  registry.contents()[content.fullId] = content;

  // 第一次生成: 记下正文与版本号
  const std::string first = registry.buildContentPayload(
      content.fullId, R"({"json":{"title":"v1","blocks":[]}})", {});
  check(first.find("\"json\"") != std::string::npos, "第一次生成写进正文");
  check(first.find("\"rev\":1") != std::string::npos, "版本号从 1 开始");
  const auto *stored = registry.findContent(content.fullId);
  check(stored != nullptr && stored->hasResult, "生成结果已记下");
  check(stored != nullptr && stored->lastJson.find("\"title\":\"v1\"") != std::string::npos,
        "正文是第一次给的那份");

  // 第二次生成失败: 版本号 +1, 正文仍是上一份
  const std::string failed = registry.buildContentPayload(
      content.fullId, {}, "generate failed on purpose");
  check(failed.find("\"rev\":2") != std::string::npos, "失败也推进版本号");
  check(failed.find("generate failed on purpose") != std::string::npos,
        "失败原因写在结果里");
  stored = registry.findContent(content.fullId);
  check(stored != nullptr && stored->hasResult, "失败不清掉已有结果");
  check(stored != nullptr && stored->lastJson.find("\"title\":\"v1\"") != std::string::npos,
        "失败保留上一份正文");

  // 内容不存在时给空串 (调用方按“这份内容已经没了”处理)
  check(registry.buildContentPayload("plugin.demo.gone", "{}", {}).empty(),
        "内容不存在时不给结果");
}

/// 边界件（FFI 桥）：事件队列 + 请求记账 + 跨堆字符串
///
/// 两个主程序都用这一份实现，所以它自己必须有测试：队列顺序 / 有界与溢出、
/// 唤醒回调、受理 ⇒ 恰好一条结果、取消幂等、按 owner 与整体结算、别名把结果交给外层。
void testFfiBridge() {
  using pluginxx::ffi::EventQueue;
  using pluginxx::ffi::RequestRegistry;

  // --- 事件队列：先进先出、poll 拼成 JSON 数组 ---
  {
    EventQueue queue(4);
    std::string emptyOut;
    check(queue.poll(0, emptyOut) == 0 && emptyOut.empty(), "empty queue poll returns 0");
    check(queue.push(R"({"seq":1})"), "push 第一条");
    check(queue.push(R"({"seq":2})"), "push 第二条");
    std::string out;
    check(queue.poll(0, out) == 2 && out == R"([{"seq":1},{"seq":2}])",
          "poll 按入队顺序拼成 JSON 数组");
    check(queue.empty() && queue.size() == 0, "poll 之后队列为空");

    // 有界：push 满了返回 false 且不丢已有事件
    for (int i = 0; i < 4; ++i) {
      check(queue.push(R"({"seq":1})"), "预热队列");
    }
    check(!queue.push(R"({"seq":9})"), "队列满时 push 返回 false");
    check(queue.size() == 4, "队列满时 push 不丢已有事件");
    check(queue.poll(0, out) == 4, "满了之后仍能取走全部");

    // 溢出：丢最旧的一条，补发一条溢出提示，再入队本体
    for (int i = 0; i < 4; ++i) {
      queue.push(R"({"seq":1})");
    }
    check(!queue.pushWithOverflow(R"({"seq":9})", R"({"type":"overflow"})"),
          "pushWithOverflow 满队列时返回 false");
    check(queue.poll(0, out) == 5, "溢出路径入队溢出提示 + 本体");
    check(out.find(R"({"type":"overflow"})") != std::string::npos,
          "溢出提示排在队列里");
    check(queue.dropped() == 1, "丢弃计数 +1");
  }

  // --- 事件队列：唤醒回调在锁外调用（回调里可以再加锁） ---
  {
    EventQueue queue(8);
    int wakeCount = 0;
    queue.setWake([&queue, &wakeCount]() {
      ++wakeCount;
      (void)queue.size(); // 回调里再加锁不能死锁
    });
    queue.push(R"({"seq":1})");
    check(wakeCount == 1, "入队触发唤醒回调");
    queue.setWake(nullptr);
    queue.push(R"({"seq":2})");
    check(wakeCount == 1, "清掉回调后不再唤醒");
  }

  // --- 请求记账：受理 ⇒ 恰好一条结果 ---
  {
    RequestRegistry registry;
    const int64_t a = registry.begin("plugin.load", "demo");
    const int64_t b = registry.begin("plugin.unload", "demo"); 
    check(a > 0 && b > a, "请求号从 1 开始单调递增");
    check(registry.size() == 2, "受理后记账有两条");

    pluginxx::ffi::RequestEntry entry;
    check(registry.settle(a, &entry) && entry.id == a && entry.op == "plugin.load" &&
              entry.owner == "demo",
          "settle 交出操作名与归属");
    check(!registry.settle(a, &entry), "同一个请求第二次 settle 返回 false（恰好一条结果）");
    check(!registry.cancel(a, &entry), "取消已收尾的请求是幂等的（返回 false）");

    // 取消：立刻结算，晚到的真实结果再也结算不上
    check(registry.cancel(b, &entry) && entry.id == b, "取消未结算的请求成功");
    check(!registry.settle(b, &entry), "取消之后真实结果被丢弃");

    // 停机：整体结算 + 不补第二条
    const int64_t c = registry.begin("capability.dispatch", "demo");
    const int64_t d = registry.begin("broadcast.publish", "");
    const auto all = registry.failAll(0);
    check(all.size() == 2, "failAll 结算全部未完成请求");
    check(registry.size() == 0, "failAll 之后记账清空");
    check(!registry.settle(c, &entry) && !registry.settle(d, &entry),
          "停机已结算的请求不再补结果");
  }

  // --- 请求记账：按 owner 结算、别名把结果交给外层 ---
  {
    RequestRegistry registry;
    const int64_t inner = registry.begin("plugin.reload.unload", "demo");
    const int64_t other = registry.begin("plugin.load", "other");
    const int64_t reload = registry.begin("plugin.reload", "demo");
    check(registry.alias(inner, reload), "内层请求可以记成外层请求的别名");

    pluginxx::ffi::RequestEntry entry;
    check(registry.settle(inner, &entry) && entry.id == reload &&
              entry.op == "plugin.reload",
          "结算内层请求时交出的是外层请求号与操作名");

    const int64_t pending = registry.begin("capability.dispatch", "demo");
    const auto hits = registry.failAllOf("demo");
    check(hits.size() == 1 && hits.front().id == pending,
          "failAllOf 只结算该 owner 名下的请求");
    check(registry.contains(other), "别的 owner 的请求不受影响");
    check(!registry.settle(pending, &entry), "按 owner 结算过的请求不再补结果");
  }

  // --- 跨堆字符串：用调用方的分配器 ---
  {
    PluginxxString text{};
    check(pluginxx::ffi::strdupTo("hello", &text, [](size_t n) { return std::malloc(n); }) ==
              PLUGINXX_RESULT_OK,
          "strdupTo 复制字符串");
    check(text.data != nullptr && text.size == 5 &&
              std::strcmp(text.data, "hello") == 0,
          "strdupTo 结果带上长度与结尾 0");
    pluginxx::ffi::freeString(&text, [](void *p) { std::free(p); });
    check(text.data == nullptr && text.size == 0, "freeString 清空字符串");
    pluginxx::ffi::freeString(nullptr, nullptr);
    check(true, "freeString 接受空指针");
  }
}

} // namespace

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  std::printf("cxx_pluginxx native test (api_version=%d, min_api_version=%d)\n",
              PLUGINXX_API_VERSION, PLUGINXX_MIN_API_VERSION);

  testScopeRef();
  testInterfaceMeta();
  testHostVtableHeader();
  testCapabilityRegistry();
  testCapabilityChainHelpers();
  testBroadcastRegistry();
  testBroadcastRateLimit();
  testCapabilityDeclarations();
  testKindRegistry();
  testUiContentKeepsLastOnFailure();
  testFfiBridge();

  std::printf("\nchecks=%d failed=%d\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
