#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <cstring>
#include <mysql/mysql.h>
#include "simplewebserver.hpp"

using namespace std;

// ===================== 数据库工具类 =====================
class MysqlDB
{
public:
    MYSQL* mysql;
    MYSQL_RES* res;
    MysqlDB()
    {
        mysql = mysql_init(nullptr);
    }

    bool connect()
    {
        // 修改为你的本地MySQL账号密码
        if (!mysql_real_connect(mysql, "127.0.0.1", "root", "123456", "room_db", 3306, nullptr, 0))
        {
            cout << "数据库连接失败: " << mysql_error(mysql) << endl;
            return false;
        }
        mysql_set_character_set(mysql, "utf8mb4");
        return true;
    }

    bool exec(string sql)
    {
        if (mysql_query(mysql, sql.c_str()))
        {
            cout << "SQL错误: " << mysql_error(mysql) << " | " << sql << endl;
            return false;
        }
        return true;
    }

    MYSQL_RES* query(string sql)
    {
        mysql_query(mysql, sql.c_str());
        res = mysql_store_result(mysql);
        return res;
    }

    void begin() { exec("START TRANSACTION;"); }
    void commit() { exec("COMMIT;"); }
    void rollback() { exec("ROLLBACK;"); }

    void close()
    {
        if (res) mysql_free_result(res);
        mysql_close(mysql);
    }
};

MysqlDB db;

// ===================== 工具函数 =====================
// 字符串分割
vector<string> split(const string& s, char sep)
{
    vector<string> ret;
    stringstream ss(s);
    string item;
    while (getline(ss, item, sep)) ret.push_back(item);
    return ret;
}

// 拼接JSON返回
string jsonResp(int code, string msg, string data = "{}")
{
    stringstream ss;
    ss << "{\"code\":" << code << ",\"msg\":\"" << msg << "\",\"data\":" << data << "}";
    return ss.str();
}

// ===================== 业务接口 =====================
// 1.学生登录校验
void api_stu_login(Request& req, Response& res)
{
    auto params = req.parse_query_string();
    string stu_no = params["stuNo"];
    string sql = "SELECT stu_id,stu_name,blacklist FROM student WHERE stu_no='" + stu_no + "'";
    MYSQL_RES* r = db.query(sql);
    MYSQL_ROW row = mysql_fetch_row(r);
    if (!row)
    {
        res.send(jsonResp(400, "学号不存在"));
        return;
    }
    string data = "{\"stuId\":" + string(row[0]) + ",\"name\":\"" + row[1] + "\",\"black\":" + string(row[2]) + "}";
    res.send(jsonResp(200, "登录成功", data));
}

// 2.多条件查询空闲教室（复合索引优化）
void api_search_room(Request& req, Response& res)
{
    auto p = req.parse_query_string();
    string campus = p["campus"];
    string build = p["buildName"];
    int floor = stoi(p["floor"]);
    int cap = stoi(p["cap"]);
    int proj = stoi(p["proj"]);

    string sql = R"(
        SELECT cr.room_id,cr.room_code,b.build_name,cr.floor,cr.capacity,cr.has_projector
        FROM classroom cr
        INNER JOIN building b ON cr.build_id = b.build_id
        WHERE b.campus = ')" + campus + R"('
        AND b.build_name = ')" + build + R"('
        AND cr.floor = )" + to_string(floor) + R"(
        AND cr.room_status = 1
        AND cr.has_projector = )" + to_string(proj) + R"(
        AND cr.capacity >= )" + to_string(cap);

    MYSQL_RES* r = db.query(sql);
    MYSQL_ROW row;
    string data = "[";
    bool first = true;
    while ((row = mysql_fetch_row(r)) != nullptr)
    {
        if (!first) data += ",";
        first = false;
        data += "{";
        data += "\"roomId\":" + string(row[0]) + ",";
        data += "\"code\":\"" + string(row[1]) + "\",";
        data += "\"build\":\"" + string(row[2]) + "\",";
        data += "\"floor\":" + string(row[3]) + ",";
        data += "\"cap\":" + string(row[4]) + ",";
        data += "\"proj\":" + string(row[5]);
        data += "}";
    }
    data += "]";
    res.send(jsonResp(200, "查询成功", data));
}

// 3.校验预约时段冲突
bool check_conflict(long long stuId, string st, string et)
{
    string sql = "SELECT COUNT(*) FROM class_reservation "
                 "WHERE stu_id=" + to_string(stuId) + " AND audit_status=1 "
                 "AND NOT (end_time <= '" + et + "' OR start_time >= '" + st + "')";
    MYSQL_RES* r = db.query(sql);
    MYSQL_ROW row = mysql_fetch_row(r);
    return atoi(row[0]) > 0;
}

// 4.提交预约申请
void api_submit_reserve(Request& req, Response& res)
{
    auto p = req.parse_query_string();
    long long stuId = stoll(p["stuId"]);
    long long roomId = stoll(p["roomId"]);
    string st = p["startTime"];
    string et = p["endTime"];
    string use = p["useText"];

    // 1.黑名单判断
    string sql_black = "SELECT blacklist FROM student WHERE stu_id=" + to_string(stuId);
    MYSQL_RES* rb = db.query(sql_black);
    MYSQL_ROW br = mysql_fetch_row(rb);
    if (atoi(br[0]) == 1)
    {
        res.send(jsonResp(400, "黑名单限制，7天内不可预约"));
        return;
    }

    // 2.时段冲突校验
    if (check_conflict(stuId, st, et))
    {
        res.send(jsonResp(400, "同一时段已有有效预约，不可重复提交"));
        return;
    }

    // 3.插入预约记录
    string sql_ins = "INSERT INTO class_reservation(stu_id,room_id,start_time,end_time,use_purpose) "
                     "VALUES(" + to_string(stuId) + "," + to_string(roomId) + ",'" + st + "','" + et + "','" + use + "')";
    db.exec(sql_ins);
    res.send(jsonResp(200, "预约提交成功，等待管理员审核"));
}

// 5.管理员审核预约
void api_audit_reserve(Request& req, Response& res)
{
    auto p = req.parse_query_string();
    long long resId = stoll(p["resId"]);
    int adminId = stoi(p["adminId"]);
    int opt = stoi(p["opt"]);
    string msg = p["msg"];

    string sql;
    if (opt == 1)
    {
        sql = "UPDATE class_reservation SET audit_status=1,audit_admin=" + to_string(adminId) +
              " WHERE res_id=" + to_string(resId);
    }
    else
    {
        sql = "UPDATE class_reservation SET audit_status=2,audit_admin=" + to_string(adminId) +
              ",reject_msg='" + msg + "' WHERE res_id=" + to_string(resId);
    }
    db.exec(sql);
    res.send(jsonResp(200, "审核完成"));
}

// 6.超时未签到生成违约（事务保证多表一致）
void api_create_violation(Request& req, Response& res)
{
    auto p = req.parse_query_string();
    long long stuId = stoll(p["stuId"]);
    long long resId = stoll(p["resId"]);

    db.begin();
    // 新增违规记录
    string sql_vio = "INSERT INTO violation_record(stu_id,res_id,vio_type) VALUES("
                     + to_string(stuId) + "," + to_string(resId) + ",1)";
    if (!db.exec(sql_vio))
    {
        db.rollback();
        res.send(jsonResp(500, "新增违规记录失败"));
        return;
    }
    // 违约次数+1，满3次拉黑7天
    string sql_upd = "UPDATE student SET violate_count=violate_count+1, "
                     "blacklist=IF(violate_count>=2,1,0), "
                     "black_end_time=IF(violate_count>=2,DATE_ADD(NOW(),INTERVAL 7 DAY),NULL) "
                     "WHERE stu_id=" + to_string(stuId);
    if (!db.exec(sql_upd))
    {
        db.rollback();
        res.send(jsonResp(500, "更新学生违约信息失败"));
        return;
    }
    // 标记预约为违约
    string sql_res = "UPDATE class_reservation SET is_violate=1 WHERE res_id=" + to_string(resId);
    if (!db.exec(sql_res))
    {
        db.rollback();
        res.send(jsonResp(500, "更新预约违约标记失败"));
        return;
    }
    db.commit();
    res.send(jsonResp(200, "违约记录生成，累计3次自动拉黑7天"));
}

// 7.教室使用率统计（GROUP BY聚合）
void api_stat_room(Request& req, Response& res)
{
    string sql = R"(
        SELECT b.build_name,cr.room_code,COUNT(res.res_id) cnt
        FROM building b
        JOIN classroom cr ON b.build_id=cr.build_id
        LEFT JOIN class_reservation res ON cr.room_id=res.room_id AND res.audit_status=1
        GROUP BY b.build_name,cr.room_code
        ORDER BY cnt DESC
    )";
    MYSQL_RES* r = db.query(sql);
    MYSQL_ROW row;
    string data = "[";
    bool first = true;
    while ((row = mysql_fetch_row(r)) != nullptr)
    {
        if (!first) data += ",";
        first = false;
        data += "{";
        data += "\"build\":\"" + string(row[0]) + "\",";
        data += "\"room\":\"" + string(row[1]) + "\",";
        data += "\"count\":" + string(row[2]);
        data += "}";
    }
    data += "]";
    res.send(jsonResp(200, "统计成功", data));
}

// ===================== 服务入口 =====================
int main()
{
    if (!db.connect()) return -1;

    // HTTP服务监听8080端口
    SimpleWeb::Server<SimpleWeb::HTTP> server;
    server.config.port = 8080;

    // 注册接口路由
    server.resource["^/api/stu/login"]["GET"] = api_stu_login;
    server.resource["^/api/search/room"]["GET"] = api_search_room;
    server.resource["^/api/reserve/submit"]["GET"] = api_submit_reserve;
    server.resource["^/api/reserve/audit"]["GET"] = api_audit_reserve;
    server.resource["^/api/violation/add"]["GET"] = api_create_violation;
    server.resource["^/api/stat/room"]["GET"] = api_stat_room;

    cout << "后端服务启动，监听 127.0.0.1:8080" << endl;
    server.start();
    db.close();
    return 0;
}