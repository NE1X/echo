# SQLite 增量迁移 v2 → v3

仅应用启动时对配置数据库执行。没有连接、修改或清理生产数据库。迁移受 `PRAGMA user_version < 3` 保护，可重复启动；原 v1/v2 表与数据保留。

新增：

- `device_pair_codes`：散列配对码、过期秒数、是否已使用。
- `devices`：SAMD51 身份、名称、散列令牌、固件版本、配对/撤销/心跳/同步时间和上报队列数。
- `device_scores`：event_id 外键关联现有 events，以及 device/campaign/game/level、完成状态、指令、格数、核心、危险次数、耗时、评级、时间来源、固件版本和接收时间。
- `device_campaigns`：设备/轮次唯一，完整通关结算对应的现有 event_id。

游戏名称、封面、简介和关卡规则在统一 `CATALOG`/`LEVELS` 中管理；解锁复用现有 `game_unlocks`，不增加第二套游戏解锁表。首次全通时向现有 game_sessions 插入汇总并调用原 affection_service，成长写原 memories。

设备事件插入、去重、成绩、整轮结算、记忆与响应保存在一个 `BEGIN IMMEDIATE` 事务；重试相同请求读取持久化响应。event_id 内容冲突不产生副作用，设备不能提交好感度值。认证只证明持有设备凭据，不是防作弊或物理行为证明。

上线前应由部署者备份实际数据库，在副本验证迁移。此 PR 不自动部署、不合并、不把开发测试数据写入生产。
