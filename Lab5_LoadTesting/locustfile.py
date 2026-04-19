from locust import HttpUser, task, between

class ServerUser(HttpUser):
    wait_time = between(1, 2)

    @task(3)
    def get_index(self):
        self.client.get("/")

    @task(2)
    def get_page2(self):
        self.client.get("/page2.html")

    @task(1)
    def get_non_existent(self):
        with self.client.get("/wrong_page.html", catch_response=True) as response:
            if response.status_code == 404:
                response.success()