td::ClientManager manager;
auto client_id = manager.create_client_id();
// somehow share the manager and the client_id with other threads,
// which will be able to send requests via manager.send(client_id, ...)
// send some dummy requests to the new instance to activate it
manager.send(client_id, ...);
const double WAIT_TIMEOUT = 10.0;  // seconds
while (true) {
    auto response = manager.receive(WAIT_TIMEOUT);
    if (response.object == nullptr) {
        continue;
    }
    if (response.request_id == 0) {
        // process response.object as an incoming update of the type td_api::Update for the client response.client_id
    } else {
        // process response.object as an answer to a request response.request_id for the client response.client_id
    }
}