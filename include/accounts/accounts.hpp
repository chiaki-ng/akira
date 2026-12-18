#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libchiaking/chiaki_ng.hpp>

#include "accounts/cooldown.hpp"
#include "accounts/session_state.hpp"
#include "app/background_work.hpp"
#include "app/ui_dispatcher.hpp"

namespace akira::accounts {

class AccountSettings;

enum class SignInOutcome {
    SignedIn,
    Rejected,
    Offline,
    Failed,
    Superseded
};

class Accounts {
public:
    using User = std::shared_ptr<libchiaking::users::PsUser>;
    using StateObserver = std::function<void()>;
    using SignedInCallback = std::function<void(SignInOutcome, const User&)>;
    using RefreshedCallback = std::function<void(bool)>;
    using RenewedObserver = std::function<void()>;
    using QrProgress = std::function<void(const libchiaking::users::QrSignInState&)>;

    Accounts(libchiaking::ChiakiNg& chiaki, AccountSettings& settings,
             libchiaking::platform::ThreadingProvider& threading, libchiaking::platform::ClockProvider& clock,
             libchiaking::platform::SecureRandomProvider& random, app::UiDispatcher& dispatcher);
    ~Accounts();

    Accounts(const Accounts&) = delete;
    Accounts& operator=(const Accounts&) = delete;

    auto activeUser() -> User;
    auto state() -> SessionState;
    auto refreshStatus() const -> ActionStatus;
    void setStateObserver(StateObserver observer);
    void setRenewedObserver(RenewedObserver observer);

    void signIn(int64_t profileId, libchiaking::users::Npsso npsso, std::string_view deviceId, SignedInCallback done);
    void signInWithQr(QrProgress progress, SignedInCallback done);
    void cancelSignIn();
    void refreshNow(RefreshedCallback done);
    [[nodiscard]] auto staySignedIn(const libchiaking::platform::StopToken& stop) -> bool;
    void forget(libchiaking::AccountId account);

private:
    class Shared;

    static constexpr std::chrono::seconds keepAlivePeriod{300};
    static constexpr std::chrono::seconds refreshCooldown{60};
    static constexpr std::chrono::seconds failedCooldown{5};

    using Delivery = std::function<void(SignInOutcome, User)>;

    auto beginSignIn(SignedInCallback done) -> std::pair<uint64_t, Delivery>;
    void retireSignInThread();
    void startSignInThread(const char* name, std::function<void(libchiaking::platform::StopToken)> work,
                           const Delivery& deliver);
    static auto outcomeOf(const libchiaking::users::SignInError& error) -> SignInOutcome;
    void keepAlive(const libchiaking::platform::StopToken& stop);
    auto keepEveryoneSignedIn(const libchiaking::platform::StopToken& stop) -> bool;
    auto correlationId() -> std::string;
    void notifyStateChanged();
    void followBackgroundWork(bool paused);

    libchiaking::ChiakiNg& chiaki;
    AccountSettings& settings;
    libchiaking::platform::ThreadingProvider& threading;
    libchiaking::platform::ClockProvider& clock;
    libchiaking::platform::SecureRandomProvider& random;
    app::UiDispatcher& dispatcher;
    std::shared_ptr<Shared> shared;
    libchiaking::platform::Thread signInThread;
    std::vector<libchiaking::platform::Thread> retiredSignInThreads;
    libchiaking::platform::Thread keepAliveThread;
    app::BackgroundWork::Subscription backgroundSubscription;
};

}
