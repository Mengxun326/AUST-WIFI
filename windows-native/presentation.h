#pragma once
#include "core.h"

namespace aust {
struct StatusText {std::wstring title, detail;};
inline StatusText statusText(const Snapshot& snapshot,const Settings& settings) {
    if(settings.credentialError) return {L"需要更新账号信息",L"保存的密码无法解密，请重新填写后保存。"};
    if(!settings.configured()) return {L"尚未配置账号",L"添加学生或教师账号后，即可登录校园网。"};
    switch(snapshot.state) {
    case State::NetworkAvailable: return {L"网络可用",L"当前连接可正常访问互联网，无需重复登录。"};
    case State::Authenticated: return {L"认证成功",settings.teacher.valid() ? L"已使用教师账号完成校园网认证。" : L"已使用学生账号完成校园网认证。"};
    case State::Checking: return {L"正在检查网络",L"正在识别校园网认证环境。"};
    case State::LoggingIn: return {L"正在登录",snapshot.message};
    case State::CoolingDown: return {L"等待重试",snapshot.message};
    case State::Paused: return {L"登录已暂停",snapshot.message};
    case State::Configuring: return {L"正在编辑账号",L"修改尚未保存，后台登录已暂停。"};
    case State::Disconnected: return {L"尚未连接校园网",snapshot.message};
    default: return {L"等待登录",snapshot.message};
    }
}
}
