#ifndef SERVICE_HPP
#define SERVICE_HPP

#include <memory>
#include <string>
#include "service/vit.hpp"

class Service {
private:
    // services
    std::shared_ptr<service::VIT> vit; bool useVIT = false;

    Service () {
        useVIT = true;

        if (useVIT) {
            vit = std::make_shared<service::VIT>("vit_large_patch16_384.onnx");
        }
    }

    Service (const Service&) = delete;
    Service& operator=(const Service&) = delete;
    Service (Service&&) = delete;
    Service& operator=(Service&&) = delete;

    ~Service() {
        if (useVIT) {
            vit.reset();
        }
    }
public:



}

#endif // SERVICE_HPP