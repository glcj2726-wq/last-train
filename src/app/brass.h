#pragma once
#include "cocos2d.h"

// All chapter panels use the same cut brass edge, in design-space coordinates.
namespace brassui {
inline void plate(cocos2d::Node* parent, cocos2d::Vec2 center, cocos2d::Size size,
                  bool bright=false, bool warn=false) {
    using namespace cocos2d;
    auto* d=DrawNode::create();
    d->setPosition(center);
    parent->addChild(d);
    const auto x=size.width/2, y=size.height/2;
    const Color4F trim=bright ? Color4F(1,.81f,.36f,1) : Color4F(.74f,.49f,.21f,1);
    const auto layer=[&](float inset,Color4F color) {
        const float w=x-inset,h=y-inset,c=h>14 ? 9.f : 5.f;
        const Vec2 points[]={{-w,-h+c},{-w+c,-h},{w-c,-h},{w,-h+c},
                             {w,h-c},{w-c,h},{-w+c,h},{-w,h-c}};
        d->drawSolidPoly(points,8,color);
    };
    layer(0,{.09f,.04f,.013f,1});
    layer(1,trim);
    layer(bright?3.f:2.f,{.18f,.10f,.04f,1});
    layer(4,warn ? Color4F(.26f,.055f,.03f,.99f) : Color4F(.025f,.103f,.113f,.99f));
    d->drawSegment({-x+13,y-4},{x-13,y-4},.55f,{.97f,.72f,.34f,.72f});
    if (y>29) for (float u : {-x+10,x-10}) for (float v : {-y+10,y-10}) {
        d->drawDot({u,v},3.4f,{.18f,.08f,.02f,1});
        d->drawDot({u,v},2.4f,trim);
        d->drawDot({u-1,v+1},.9f,{1,.9f,.58f,1});
    }
}
} // namespace brassui
