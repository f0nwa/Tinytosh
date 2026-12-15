#include "BambuSession.h"
#include <cassert>
#include <cstdio>

struct Broker {
    int subscriptions=0, requests=0;
    bool canSubscribe=true, canPublish=true;
    bool subscribe(const char*) { ++subscriptions; return canSubscribe; }
    bool publish(const char*, const char*) { ++requests; return canPublish; }
};
int main() {
    Broker mqtt;
    BambuSession session;
    using Result = BambuSession::Result;
    mqtt.canSubscribe=false;
    assert(session.start(mqtt,"report","request",0)==Result::SubscribeFailed);
    assert(mqtt.requests==0);
    mqtt.canSubscribe=true;
    mqtt.canPublish=false;
    assert(session.start(mqtt,"report","request",5)==Result::PublishFailed);
    mqtt.canPublish=true;
    assert(session.start(mqtt,"report","request",0xfffffff0u)==Result::Sent);
    assert(!session.retryDue(1000));
    assert(session.retryDue(6000));
    assert(session.start(mqtt,"report","request",6000,true)==Result::Sent);
    assert(!session.retryDue(12500));
    assert(!session.timedOut(25000) && session.timedOut(30000));
    session.received();
    assert(!session.retryDue(60000) && !session.timedOut(60000));
    assert(session.start(mqtt,"report","request",90000)==Result::Sent);
    session.received();
    assert(!session.retryDue(95000));
    assert(mqtt.subscriptions==5 && mqtt.requests==4);
    puts("bambu_session_test: passed");
}
