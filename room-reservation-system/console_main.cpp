#include <iostream>
#include <cstring>
#include <mysql/mysql.h>
#include <string>
#include <iomanip>
using namespace std;

// 数据库操作封装类
class DBHelper {
private:
    MYSQL* mysql;
    MYSQL_RES* res;
    MYSQL_ROW row;
public:
    DBHelper() {
        mysql = mysql_init(nullptr);
    }

    // 连接数据库
    bool connect() {
        if (!mysql_real_connect(mysql, "localhost", "root", "123456", "room_db", 3306, nullptr, 0)) {
            cout << "数据库连接失败：" << mysql_error(mysql) << endl;
            return false;
        }
        mysql_set_character_set(mysql, "utf8mb4");
        return true;
    }

    // 执行无返回SQL（增删改、建表）
    bool execSql(const string& sql) {
        if (mysql_query(mysql, sql.c_str())) {
            cout << "SQL执行失败：" << mysql_error(mysql) << " SQL:" << sql << endl;
            return false;
        }
        return true;
    }

    // 查询SQL，返回结果集
    MYSQL_RES* querySql(const string& sql) {
        if (mysql_query(mysql, sql.c_str())) {
            cout << "查询失败：" << mysql_error(mysql) << endl;
            return nullptr;
        }
        res = mysql_store_result(mysql);
        return res;
    }

    // 获取受影响行数
    int getAffectedRows() {
        return mysql_affected_rows(mysql);
    }

    // 开启事务
    void beginTrans() {
        execSql("START TRANSACTION;");
    }
    // 提交事务
    void commitTrans() {
        execSql("COMMIT;");
    }
    // 回滚事务
    void rollbackTrans() {
        execSql("ROLLBACK;");
    }

    // 初始化全部数据表（对应报告6张表）
    void createAllTable() {
        // 1.教学楼表 building
        string sql_build = R"(
        CREATE TABLE IF NOT EXISTS building(
            build_id INT PRIMARY KEY AUTO_INCREMENT COMMENT '楼栋主键ID',
            build_name VARCHAR(30) NOT NULL COMMENT '楼栋名称',
            campus VARCHAR(20) NOT NULL COMMENT '所属校区',
            floor_total TINYINT NOT NULL COMMENT '总楼层',
            create_time DATETIME DEFAULT NOW()
        )ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='教学楼信息表';
        )";
        execSql(sql_build);

        // 2.教室表 classroom 带复合索引
        string sql_classroom = R"(
        CREATE TABLE IF NOT EXISTS classroom (
            room_id BIGINT PRIMARY KEY AUTO_INCREMENT,
            build_id INT NOT NULL,
            room_code VARCHAR(10) NOT NULL,
            floor TINYINT NOT NULL,
            capacity INT NOT NULL,
            has_projector TINYINT DEFAULT 0,
            room_status TINYINT DEFAULT 1 COMMENT '0维修,1正常,2禁用',
            FOREIGN KEY (build_id) REFERENCES building(build_id),
            KEY idx_build_floor_status (build_id,floor,room_status,has_projector)
        )ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='教室资源表';
        )";
        execSql(sql_classroom);

        // 3.学生表 student
        string sql_stu = R"(
        CREATE TABLE IF NOT EXISTS student (
            stu_id BIGINT PRIMARY KEY AUTO_INCREMENT,
            stu_no VARCHAR(20) NOT NULL UNIQUE,
            stu_name VARCHAR(10) NOT NULL,
            phone VARCHAR(11),
            violate_count TINYINT DEFAULT 0,
            blacklist TINYINT DEFAULT 0,
            black_end_time DATETIME NULL,
            create_time DATETIME DEFAULT NOW(),
            update_time DATETIME DEFAULT NOW() ON UPDATE NOW(),
            KEY idx_stuno(stu_no)
        )ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='学生表';
        )";
        execSql(sql_stu);

        // 4.管理员表 admin
        string sql_admin = R"(
        CREATE TABLE IF NOT EXISTS admin(
            admin_id INT PRIMARY KEY AUTO_INCREMENT,
            username VARCHAR(20) NOT NULL UNIQUE,
            password VARCHAR(32) NOT NULL,
            admin_name VARCHAR(10),
            manage_build VARCHAR(50)
        )ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='管理员表';
        )";
        execSql(sql_admin);

        // 5.预约记录表 class_reservation
        string sql_res = R"(
        CREATE TABLE IF NOT EXISTS class_reservation(
            res_id BIGINT PRIMARY KEY AUTO_INCREMENT,
            stu_id BIGINT NOT NULL,
            room_id BIGINT NOT NULL,
            start_time DATETIME NOT NULL,
            end_time DATETIME NOT NULL,
            use_purpose VARCHAR(100),
            audit_status TINYINT DEFAULT 0 COMMENT '0待审,1通过,2驳回',
            sign_status TINYINT DEFAULT 0 COMMENT '0未签到,1已签到',
            is_violate TINYINT DEFAULT 0,
            audit_admin INT NULL,
            reject_msg VARCHAR(200),
            create_time DATETIME DEFAULT NOW(),
            FOREIGN KEY (stu_id) REFERENCES student(stu_id),
            FOREIGN KEY (room_id) REFERENCES classroom(room_id),
            FOREIGN KEY (audit_admin) REFERENCES admin(admin_id),
            KEY idx_room_time(room_id,start_time,end_time),
            KEY idx_stu_time(stu_id,start_time)
        )ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='预约申请表';
        )";
        execSql(sql_res);

        // 6.违规记录表 violation_record
        string sql_violate = R"(
        CREATE TABLE IF NOT EXISTS violation_record(
            vio_id BIGINT PRIMARY KEY AUTO_INCREMENT,
            stu_id BIGINT NOT NULL,
            res_id BIGINT NOT NULL,
            vio_type TINYINT COMMENT '1超时未签到',
            punish_day INT DEFAULT 7,
            record_time DATETIME DEFAULT NOW(),
            FOREIGN KEY (stu_id) REFERENCES student(stu_id),
            FOREIGN KEY (res_id) REFERENCES class_reservation(res_id)
        )ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='违规记录表';
        )";
        execSql(sql_violate);
        cout << "所有数据表初始化完成！" << endl;
    }

    // 关闭连接
    void close() {
        if (res) mysql_free_result(res);
        mysql_close(mysql);
    }
};

// 全局数据库对象
DBHelper db;

// ===================== 学生功能模块 =====================
// 1.学生注册
void stuRegister() {
    string no, name, phone;
    cout << "=== 学生注册 ===" << endl;
    cout << "输入学号："; cin >> no;
    cout << "输入姓名："; cin >> name;
    cout << "输入手机号："; cin >> phone;
    string sql = "INSERT INTO student(stu_no,stu_name,phone) VALUES('" + no + "','" + name + "','" + phone + "');";
    if (db.execSql(sql)) cout << "注册成功！" << endl;
}

// 2.筛选空闲教室（多条件查询，使用复合索引）
void searchFreeRoom() {
    string buildName;
    int floor, needCap, hasProj;
    cout << "=== 空闲教室查询 ===" << endl;
    cout << "输入楼栋名称："; cin >> buildName;
    cout << "楼层："; cin >> floor;
    cout << "最小容纳人数："; cin >> needCap;
    cout << "是否需要投影(0否1是)："; cin >> hasProj;

    string sql = "SELECT cr.room_id,cr.room_code,cr.capacity FROM classroom cr "
                 "INNER JOIN building b ON cr.build_id = b.build_id "
                 "WHERE b.build_name='" + buildName + "' AND cr.floor=" + to_string(floor) +
                 " AND cr.room_status=1 AND cr.has_projector=" + to_string(hasProj) +
                 " AND cr.capacity>=" + to_string(needCap);
    MYSQL_RES* res = db.querySql(sql);
    MYSQL_ROW row;
    cout << "\n教室ID\t教室编号\t容纳人数" << endl;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        cout << row[0] << "\t" << row[1] << "\t\t" << row[2] << endl;
    }
    mysql_free_result(res);
}

// 3.预约冲突校验：同一学生同时段不能有已通过预约
bool checkConflict(long long stuId, string st, string et) {
    string sql = "SELECT COUNT(*) FROM class_reservation WHERE stu_id=" + to_string(stuId) +
                 " AND audit_status=1 AND NOT (end_time<='" + et + "' OR start_time>='" + st + "')";
    MYSQL_RES* res = db.querySql(sql);
    MYSQL_ROW row = mysql_fetch_row(res);
    int cnt = atoi(row[0]);
    mysql_free_result(res);
    return cnt > 0;
}

// 4.提交教室预约
void submitReserve() {
    long long stuId, roomId;
    string start, end, use;
    cout << "=== 提交预约 ===" << endl;
    cout << "学生ID："; cin >> stuId;
    cout << "教室ID："; cin >> roomId;
    cout << "开始时间(yyyy-mm-dd HH:MM:SS)："; cin >> start;
    cout << "结束时间："; cin >> end;
    cin.ignore();
    cout << "使用用途："; getline(cin, use);

    // 黑名单拦截
    string sql_black = "SELECT blacklist FROM student WHERE stu_id=" + to_string(stuId);
    MYSQL_RES* r1 = db.querySql(sql_black);
    MYSQL_ROW rb = mysql_fetch_row(r1);
    if (atoi(rb[0]) == 1) {
        cout << "您处于黑名单，7天内禁止预约！" << endl;
        mysql_free_result(r1);
        return;
    }
    mysql_free_result(r1);

    // 冲突校验
    if (checkConflict(stuId, start, end)) {
        cout << "同一时段已有有效预约，提交失败！" << endl;
        return;
    }

    string sql_ins = "INSERT INTO class_reservation(stu_id,room_id,start_time,end_time,use_purpose) "
                     "VALUES(" + to_string(stuId) + "," + to_string(roomId) + ",'" + start + "','" + end + "','" + use + "');";
    if (db.execSql(sql_ins)) cout << "预约申请提交成功，等待管理员审核！" << endl;
}

// ===================== 管理员功能模块 =====================
// 1.审核预约
void auditReserve() {
    long long resId, adminId;
    int opt;
    string msg;
    cout << "=== 预约审核 ===" << endl;
    cout << "预约ID："; cin >> resId;
    cout << "管理员ID："; cin >> adminId;
    cout << "1通过 2驳回："; cin >> opt;
    cin.ignore();
    if (opt == 2) {
        cout << "驳回备注："; getline(cin, msg);
        string sql = "UPDATE class_reservation SET audit_status=2,audit_admin=" + to_string(adminId) +
                     ",reject_msg='" + msg + "' WHERE res_id=" + to_string(resId);
        db.execSql(sql);
    } else {
        string sql = "UPDATE class_reservation SET audit_status=1,audit_admin=" + to_string(adminId) +
                     " WHERE res_id=" + to_string(resId);
        db.execSql(sql);
    }
    cout << "审核操作完成！" << endl;
}

// 2.自动生成违约记录 + 更新黑名单（事务包裹，保证一致性）
void createViolation() {
    long long stuId, resId;
    cout << "=== 超时违约处理 ===" << endl;
    cout << "学生ID："; cin >> stuId;
    cout << "预约ID："; cin >> resId;

    db.beginTrans();
    // 插入违规记录
    string sql_vio = "INSERT INTO violation_record(stu_id,res_id,vio_type) VALUES("
                     + to_string(stuId) + "," + to_string(resId) + ",1);";
    if (!db.execSql(sql_vio)) {
        db.rollbackTrans();
        cout << "新增违规失败，事务回滚" << endl;
        return;
    }
    // 违约次数+1，满3次拉黑7天
    string sql_upd = "UPDATE student SET violate_count=violate_count+1, "
                     "blacklist=IF(violate_count>=2,1,0), "
                     "black_end_time=IF(violate_count>=2,DATE_ADD(NOW(),INTERVAL 7 DAY),NULL) "
                     "WHERE stu_id=" + to_string(stuId);
    if (!db.execSql(sql_upd)) {
        db.rollbackTrans();
        cout << "更新学生违约信息失败，事务回滚" << endl;
        return;
    }
    // 标记预约为违约
    string sql_res = "UPDATE class_reservation SET is_violate=1 WHERE res_id=" + to_string(resId);
    if (!db.execSql(sql_res)) {
        db.rollbackTrans();
        cout << "更新预约违约标记失败，事务回滚" << endl;
        return;
    }
    db.commitTrans();
    cout << "违约记录生成成功，累计3次自动加入黑名单7天！" << endl;
}

// 3.教室使用率统计（聚合GROUP BY）
void statRoomUsage() {
    string sql = "SELECT b.build_name,cr.room_code,COUNT(res.res_id) AS reserve_count "
                 "FROM building b JOIN classroom cr ON b.build_id=cr.build_id "
                 "LEFT JOIN class_reservation res ON cr.room_id=res.room_id AND res.audit_status=1 "
                 "GROUP BY b.build_name,cr.room_code ORDER BY reserve_count DESC";
    MYSQL_RES* res = db.querySql(sql);
    MYSQL_ROW row;
    cout << "\n楼栋\t教室\t预约总次数" << endl;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        cout << row[0] << "\t" << row[1] << "\t" << row[2] << endl;
    }
    mysql_free_result(res);
}

// ===================== 菜单界面 =====================
void showMainMenu() {
    cout << "\n===== 校园空教室智能预约管理系统 =====" << endl;
    cout << "【学生功能】" << endl;
    cout << "1.学生注册" << endl;
    cout << "2.查询空闲教室" << endl;
    cout << "3.提交教室预约" << endl;
    cout << "【管理员功能】" << endl;
    cout << "4.审核预约申请" << endl;
    cout << "5.生成超时违约记录(事务)" << endl;
    cout << "6.教室使用率统计" << endl;
    cout << "0.退出系统" << endl;
    cout << "请输入功能序号：";
}

int main() {
    // 连接数据库
    if (!db.connect()) {
        return -1;
    }
    // 自动创建全部数据表
    db.createAllTable();

    int op;
    while (true) {
        showMainMenu();
        cin >> op;
        switch (op) {
            case 1: stuRegister(); break;
            case 2: searchFreeRoom(); break;
            case 3: submitReserve(); break;
            case 4: auditReserve(); break;
            case 5: createViolation(); break;
            case 6: statRoomUsage(); break;
            case 0:
                db.close();
                cout << "系统退出，数据库连接关闭" << endl;
                return 0;
            default:
                cout << "输入错误，请选择0-6！" << endl;
        }
    }
}