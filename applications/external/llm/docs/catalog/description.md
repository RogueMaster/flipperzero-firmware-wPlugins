# LLM

Ask questions to tiny language models that run on the Flipper Zero itself, without a phone nor a network.

## Use

- Choose a model: each one knows a single subject.
- Write a question in English and press **ask**. Hold the delete key to erase faster.
- Scroll the answer with up and down. Back goes to the question.

## Models

There are eleven of them: BadUSB, Bluetooth, Flipper, GPIO, iButton, Infrared, NFC, RFID, Sub-GHz, U2F and WiFi Board. They were trained on questions about the Flipper Zero and its applications.

They are very small and **can be wrong**: check what matters.

To add a model, copy its .tlm file to apps_data/llm on the SD card. It takes the place of the one that has the same name.

## Links

- [Source code](https://github.com/goabonga/flipper-llm)
- [Models and their training](https://huggingface.co/goabonga/flipper-llm)
