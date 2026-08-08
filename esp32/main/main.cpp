#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <thread>
#include <mutex>
#include <cmath>

#include <serial/serial.h>

struct Sample
{
    float angle;
    float hall;
    float emf;
};

std::vector<Sample> samples;
std::mutex samples_mutex;

void serial_thread()
{
    serial::Serial ser(
        "/dev/ttyUSB0",
        115200,
        serial::Timeout::simpleTimeout(100)
    );

    while (true)
    {
        std::string line = ser.readline();

        std::stringstream ss(line);

        std::string item;

        Sample s;

        std::getline(ss, item, ',');
        s.angle = std::stof(item);

        std::getline(ss, item, ',');
        s.hall = std::stof(item);

        std::getline(ss, item, ',');
        s.emf = std::stof(item);

        {
            std::lock_guard<std::mutex> lock(samples_mutex);

            samples.push_back(s);

            if (samples.size() > 5000)
            {
                samples.erase(samples.begin());
            }
        }
    }
}

int main()
{
    std::thread(serial_thread).detach();

    while (true)
    {
        {
            std::lock_guard<std::mutex> lock(samples_mutex);

            if (!samples.empty())
            {
                auto &s = samples.back();

                std::cout
                    << "Angle: " << s.angle
                    << " Hall: " << s.hall
                    << " EMF: " << s.emf
                    << std::endl;
            }
}